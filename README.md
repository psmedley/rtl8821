# RTL8821 - Realtek RTL8821AE / RTL8821CE PCIe WiFi for OS/2 and ArcaOS

One native mixed 16/32-bit OS/2 physical device driver (`RTL8821.OS2`) supporting both Realtek 802.11ac one-stream PCI Express adapters (mini PCIe and M.2 cards):

| Adapter | PCI id | Driver | Firmware | Back end |
|---|---|---|---|---|
| Realtek **RTL8821AE** | `10EC:8821` | `RTL8821.OS2` | `RTL8821AE.FW` | `src/rtw/` |
| Realtek **RTL8821CE** | `10EC:C821`, `10EC:B821` | `RTL8821.OS2` | `RTL8821CE.FW` | `src/rtw88/` |

At boot the driver detects which card is installed by PCI device ID (`10EC:8821` -> RTL8821AE back end; `10EC:C821` / `10EC:B821` -> RTL8821CE back end) and dispatches all hardware operations to the matching back end at run time (`src/rtl_mux.c`).

Built as a mixed 16/32-bit LX `PHYSDEVICE` driver (following the `exp/mixed-16-32` architecture of [psmedley/iwlwifi](https://github.com/psmedley/iwlwifi)), all 16-bit OS/2 and NDIS 2.0.1 entry points live in a small `DATA16`/`CODE16` shim while all OS/2 plumbing, `wlan/sta.c`, `rtw/`, and `rtw88/` run as flat 32-bit Ring-0 code (`CODE32`/`DGROUP`, locked with `KernVMLock`) with no 64 KB segment limit. It shows the adapter to the system in two ways:

* a **GenMAC-compatible device** (`\DEV\WRND32$`), so the ArcaOS **Wireless LAN Monitor** and `wpa_supplicant` manage it,
* an **NDIS 2.0.1 MAC** (`RTL8821_NIF`), so the OS/2 TCP/IP stack binds to it as `lanN`.

## Where each part comes from

| Part | Comes from |
|---|---|
| Mixed 16/32-bit OS/2 plumbing (`src/os2/`): LX `PHYSDEVICE` headers (`RTWHLP$` -> `WRND32$`), SMP-safe 16/32-bit thunks, KEE memory/locks, PCI configuration, flat BAR2 MMIO (8/16/32-bit), interrupt and serialized 16-bit context hook, NDIS MAC, GenMAC OIDs, status and debug channel | the **iwlwifi** OS/2 driver ([psmedley/iwlwifi](https://github.com/psmedley/iwlwifi), `exp/mixed-16-32` branch), itself modeled on `uniaud32` / MultiMac and derived from the QCA6174 and RTL88EU drivers |
| The chip-independent station (`src/wlan/`): scan table, authentication / association, WPA2 keys from the supplicant, EAPOL queue, Ethernet <-> 802.11, Block Ack reorder buffer (4 sessions), 5 GHz band preference | the same iwlwifi driver plus RTL8821 additions (`BAND`, 4 BA sessions, `EV` log, `hw_cmd`) |
| Runtime chipset dispatcher (`src/rtl_mux.c`) | unifies `rtw/` and `rtw88/` behind `wlan/hw.h` (`hw_ops_t`) |
| RTL8821AE chip layer (`src/rtw/`): power-on, LLT, firmware download, MAC / BB / AGC / RF tables, band and channel, 5 GHz transmit power, eFuse, firmware IQ calibration, receiver gain, CAM keys, TX descriptor, RX status, rate ladder | the **RTL8821AU** USB driver of OS2World's [DRV-NET-RTLUSBWifi](https://github.com/OS2World/DRV-NET-RTLUSBWifi) ([`rtl8821au/`](https://github.com/OS2World/DRV-NET-RTLUSBWifi/tree/main/rtl8821au)) + PCIe DMA/power from Linux **rtlwifi** `rtl8821ae` |
| RTL8821CE back end (`src/rtw88/`): power sequences, firmware download through the reserved page and the DDMA engine, FIFO / LLT / H2C queue set-up, MAC init, register tables, channel switch (20/40/80 MHz), eFuse, WiFi-only Bluetooth coexistence, buffer-descriptor rings, keys, port registers | Linux **rtw88** (`main.c`, `mac.c`, `pci.c`, `fw.c`, `phy.c`, `efuse.c`, `tx.c`, `sec.c`, `coex.c`, `rtw8821c.c`, `rtw8821c_table.c`); the station steps and the rate ladder as in the 8821AE back end |

## What it does

* Scan of 2.4 GHz (1-13) and 5 GHz (36-64, 100-140 passive, 149-165), the networks in the Wireless LAN Monitor.
* Join an open or WPA2-PSK (CCMP) network: open authentication, association (HT, 40 MHz and 80 MHz (VHT) channels when the access point uses them on the RTL8821CE; the RTL8821AE stays at 20 MHz; WMM), the 4-way and group handshakes through `wpa_supplicant`, keys in the chip's CAM (hardware CCMP).
* IP over WiFi through the normal TCP/IP stack: configure `lanN` for DHCP or a static address as for any adapter (unlike the USB drivers, there is no DHCP client inside this driver).
* Receive aggregation (A-MPDU): the chip answers with block acks, `wlan/sta.c` puts frames back in order (up to 4 concurrent sessions).
* Transmit rates from the signal strength (the 8821AU ladder: OFDM up to 36 Mbit/s, CCK at the edge of 2.4 GHz), handshake / ARP / DHCP frames at 1 Mbit/s (6 Mbit/s on 5 GHz); receiver gain follows the signal.
* Beacon loss (10 s) is reported to the station, which leaves; the supplicant or the monitor rejoins.
* Interrupts: MSI when the ACPI PSD driver offers it (shows on its own IRQ in the hardware manager), otherwise the legacy line; the driver registers with the Resource Manager. `MSI = 0` / `RM = 0` in `PROTOCOL.INI` turn these off.
* RTL8821CE: the antenna and the radio grant are given to WiFi (coexistence "WiFi only"); the firmware calibrates (IQK) before each association.

Band: a 5 GHz access point of the wanted SSID is preferred when its signal is good (-65 dBm or better), with a fall back to 2.4 GHz if joining it fails; `BAND = 5` or `BAND = 2.4` in `[RTL8821_NIF]` in `PROTOCOL.INI` restricts the choice (see `install/PROTOCOL.INI.example`).

Measured: 5.2 MB/s download on 5 GHz (VHT80) on an RTL8821CE, equal to Windows on the same laptop; about 2.6-2.8 MB/s on 20 MHz 2.4 GHz.

Not done: 40 / 80 MHz on the RTL8821AE, transmit at HT / VHT rates and transmit aggregation, power save, Bluetooth (both chips are WiFi + Bluetooth combos; the Bluetooth half is not used), WEP / TKIP / WPA3, the RTL8812AE (2x2) and the RTL8822 family; for the RTL8821CE also the per-rate transmit power table, the regulatory power limits and thermal power tracking (the eFuse base power is used, as in the RTL8821AU / AE drivers).

## Install

1. Copy `bin\RTL8821.OS2`, `install\RTL8821.NIF`, and the firmware file(s) (`bin\RTL8821AE.FW` and/or `bin\RTL8821CE.FW`) to `C:\IBMCOM\MACS`.
2. `CONFIG.SYS`: `DEVICE=C:\IBMCOM\MACS\RTL8821.OS2 /V`. Only one `WRND32$` driver can be loaded: remove or `REM` GenMAC, the RTL USB drivers, the old split `RTL8821AE.OS2` / `RTL8821CE.OS2`, the iwlwifi or the QCA6174 driver line.
3. `PROTOCOL.INI`: bind `RTL8821_NIF` as in `install\PROTOCOL.INI.example` (MPTS can do it too, with `RTL8821.NIF`).
4. `STARTUP.CMD`: add the `copy /b` line(s) from `install\STARTUP.CMD.example` (once per boot). You can copy just the `.FW` for your card or keep both `if exist ... copy /b` lines — the driver recognises which chipset is present and cleanly ignores the firmware for the other chipset.
5. Reboot. `copy \DEV\WRND32$ con` shows the state; `STATE=0064 READY` means the chip is up. The `MAC=` line says which address is on the air: the adapter's own (`(adapter)`), the one from `PROTOCOL.INI` (`NETADDRESS`), or - when TCP/IP bound before the firmware was copied in - a placeholder the driver made up at boot (`02:...`, the same at every boot; it works, but it is not the card's own). To use the card's own address, run `RTWMAC.CMD` once (it writes `NETADDRESS` into `PROTOCOL.INI`) and reboot, or make the firmware `copy` run before NETBIND.
6. Use the Wireless LAN Monitor, or for a first test of an open network: `echo join MyNetwork > \DEV\WRND32$`.

**Where to run the firmware copy.** It must run before anything uses the adapter: before the interface is configured (`lanN` up, DHCP), the Wireless LAN Monitor or `wpa_supplicant`. `STARTUP.CMD` does that, and so does a script that runs before TCP/IP starts (e.g. `B4TCP.CMD`). The copy is safe to run again: if the adapter is already running, the driver ignores it and keeps what it has (`[firmware copy ignored]` on COM1); if an earlier start failed, a new copy retries it. It takes about a second. With `NETADDRESS` set by `RTWMAC.CMD`, the order against NETBIND no longer matters.

Firmware, both Realtek's from linux-firmware (the files Linux loads for these chips), redistributed under `bin\LICENCE.rtlwifi_firmware.txt`:

* `RTL8821AE.FW` = `rtlwifi/rtl8821aefw_29.bin`. The RTL8821AU driver's `RTL8821AU.FW` (Realtek's version 42 "nic" image) is accepted as well; with it the firmware IQ calibration runs after 5 GHz joins.
* `RTL8821CE.FW` = `rtw88/rtw8821c_fw.bin` (version 24.11).

## If nothing happens at boot

The driver prints its findings at boot without `/V` (silence them with `/Q`):

```
RTL8821: found 10EC:C821 bus 03 dev 00 fn 0 IRQ 0B registers at F7D00000
RTL8821: ready; copy the firmware file to \DEV\WRND32$ (STARTUP.CMD).
```

* **No `RTL8821:` line at all**: the driver was not loaded or did not get as far as printing. Check the `DEVICE=` line (full path) and that it comes after `PROTMAN.OS2` and the other NDIS lines. `/B` makes the driver beep the number of the step it reached (n short beeps, a pause, again) - the last group counted is where it stopped; `/S1` ... `/S9` end the start-up after that step (to find a step that hangs the boot).
* **"no Realtek RTL8821AE / RTL8821CE adapter found"**: OS/2 does not see a supported card (`pci.exe` / Hardware Manager will confirm the PCI ID).
* **Loaded, but `STATE=0000 DOWN` and `FWFILE ... missing` after the STARTUP.CMD copy**: the firmware was not accepted. The `WRITE` line of `copy \DEV\WRND32$ con` says why: `head=` is the first four bytes of what was written (the CE firmware starts `2188`, the AE firmware `0121`), `kind=1` is matching firmware, `kind=2` is firmware for the other chipset (ignored), `kind=3` is text, `err=1 rc=2` means no memory for it. No `WRITE streams=0001` at all means the copy never reached the driver.
* **Joins, then drops**: the `EV` lines of the status text are a log of the link (time in ms, code, argument; the codes are in `src/wlan/wlan.h`): who asked to leave (the host, the AP with its reason code, or the driver's own beacon timeout) and what happened before. Send the whole status text taken right after a drop.
* **"NDIS MAC is not registered"**: `[RTL8821_NIF]` is missing in `PROTOCOL.INI` or `PROTMAN$` is loaded after the driver. The adapter still works as a GenMAC device, but TCP/IP cannot bind it.

## Reading the state

`copy \DEV\WRND32$ con` (or `> file`) prints `KEY=VALUE` lines. The general ones are those of the iwlwifi driver (`MIXED32`, `STATE`, `MAC`/`HWMAC`, `LINK`, `BAND`, `DATA`, `NDIS`, `BA`, `EV`, `NET=` per network, the last GenMAC requests). The active back end adds:

RTL8821AE:

| Line | Meaning |
|---|---|
| `RTW step= warm= SYSCFG= cut= pwrfail= lltfail=` | bring-up step (docs/ARCHITECTURE.md section 5), whether the chip was still on, `REG_SYS_CFG`, the failing power-sequence entry, the failing LLT entry |
| `FW ver= sub= tries= chksum= ready= MCUFWDL= H2CBUSY=` | firmware version, download attempts, checksum report, `WINTINI_RDY`, the register, firmware commands that found no free box |
| `EFUSE ok= used= xtal= rfe= pa2g/lna2g/pa5g/lna5g= thermal=` | the eFuse: decoded, bytes used, crystal trim, RFE type, external amplifiers |
| `PHY ch= band= igi= txp5= ofdm= ht= grp= IQK ...` | channel, band, receiver gain, 5 GHz power indexes, IQ calibration counters |
| `CHK`, `REGS`, `TRX`, `RX`, `TX` | read-backs after bring-up, live registers, ring positions and counters |

RTL8821CE (details in docs/RTL8821CE.md):

| Line | Meaning |
|---|---|
| `R88 step= warm= SYSCFG1= cut= pwrfail=` | bring-up step, whether the chip was still on, `REG_SYS_CFG1`, the failing power-sequence entry |
| `FW ver= sub= h2cfmt= FWERR= MCUFW= FWDBG7= H2CBUSY= H2CSEQ=` | firmware header, where a download failed, `REG_MCUFW_CTRL` (`xxxxC078` = running), `REG_FW_DBG7` |
| `EFUSE ok= rfe= pkg1= btg= tables= xtal= board= bt= swing= thermal= ant=` | eFuse fields, the register-table variant in use, whether the antenna switch was set |
| `PHY ch= width= band= igi= txp cck/ofdm/ht= IQK ...` | channel, width, receiver gain, transmit power indexes, IQK counters |
| `REGS`, `TRX`, `RX`, `RXRATE`, `TX` | live registers (ring indexes included), ring positions, receive rate histogram (CCK / OFDM / HT MCS / VHT) and bandwidth counts (20/40/80), FIFO overflows, counters |
| `LATUS`, `NDISIND`, `DMAPOOL` | driver latency (average / maximum, microseconds), frames indicated to NDIS, DMA pool use (also on the AE) |

## Debug commands

`echo <command> > \DEV\WRND32$` (note the space before `>`). Values are hexadecimal; results go to COM1.

Both chipsets: `up` (retry a failed start), `scan`, `join <ssid>` (open network), `leave`, `r <reg>` (32-bit read), `r1 <reg>`, `w1|w2|w4 <reg> <value>`, `rf <reg> [value]`, `ch <channel>` (not while joined; `ch 24` = channel 36), `iqk <mode>`, `dig <igi>` / `dig 0` (fixed / automatic receiver gain), `rate <code>` / `rate ff` (fixed / automatic data rate: 0-3 CCK, 4-B OFDM 6-54), `ctl <code>`, `down`.
RTL8821AE only: `txp 0|1` (5 GHz eFuse power), `bsw 0|1` (external antenna band switch of single-antenna boards), `lck`.

## Building

Linux (cross): Open Watcom 2.0 (`wcc386`, `wasm`, `wlink`, `binl64` on `PATH`, `WATCOM` set, `INCLUDE` empty), then `make -C src`. OS/2: `build.cmd` in `src`. No NASM or IBM DDK required. Flags and rules: [BUILD.md](BUILD.md). The register tables are generated: `src/rtw/rtw_tbl.c` by `tools/gen_tbl.py ... pcie`, `src/rtw88/r88_tbl.c` by `tools/gen_tbl88.py`. Host tests of the shared station code: `sh tests/llc/run.sh`, `sh tests/ba_reorder/run.sh`.

## Layout

```
src/os2/       Mixed 16/32-bit OS/2 plumbing (from iwlwifi exp/mixed-16-32; BAR2 selection and 8/16/32-bit MMIO)
src/wlan/      Chip-independent station (wlan/sta.c) and hw.h (hw_ops_t back-end contract)
src/rtl_mux.c  Runtime PCI dispatcher selecting rtw/ (RTL8821AE) or rtw88/ (RTL8821CE)
src/rtw/       RTL8821AE back end (g_rtw_ops)
src/rtw88/     RTL8821CE back end (g_r88_ops)
install/       RTL8821.NIF, PROTOCOL.INI.example, STARTUP.CMD.example, RTWMAC.CMD
bin/           RTL8821.OS2, RTL8821AE.FW, RTL8821CE.FW, the firmware licence
docs/          ARCHITECTURE.md (unified architecture + RTL8821AE), RTL8821CE.md
tests/         Host tests of wlan/sta.c (from the iwlwifi driver)
tools/         gen_tbl.py (RTL8821A tables), gen_tbl88.py (RTL8821C tables)
```

Source comments that name `rtl8821au/src/...` mean the RTL8821AU driver in [OS2World/DRV-NET-RTLUSBWifi](https://github.com/OS2World/DRV-NET-RTLUSBWifi/tree/main/rtl8821au/src), where the RTL8821AE driver started.

## Licence

GPL-2.0-only (`COPYING`). The chip code derives from Realtek's Linux drivers: the vendor 8821au driver (GPL-2.0, through `rtl8821au/`), rtlwifi (GPL-2.0) and rtw88 (GPL-2.0 OR BSD-3-Clause, used here under the GPL); the OS/2 and station code is the iwlwifi driver's (GPL-2.0-only). The firmware is Realtek's binary, redistributable under its own licence. See [PROVENANCE.md](PROVENANCE.md).
