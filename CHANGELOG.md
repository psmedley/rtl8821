# Changelog

## 0.0.16 "dev" (2026-12-04)

Dave McKenna, 0.0.15: `rdu` and the receive FIFO overflow stay at 0 (the larger ring did its job), the speed did not change
(5.17 MB/s with one download, 3.46 + 3.49 = 6.9 MB/s with two).

* `LATUS`: the run counts behind the two averages were 16-bit and wrapped after 65,535 hook runs, which made the averages
  of a long session look about four times too large (0.0.15 double-download file: 553 / 470 us shown, about 130 / 110 us
  real). They are 32-bit now.

## 0.0.15 "dev" (2026-12-04)

Dave McKenna, 0.0.14 (MSI): the card is on its own interrupt (IRQ 54), `SPUR=0000`, STARTUP.CMD no longer traps or hangs,
two downloads at once give 3.35 + 3.39 = 6.74 MB/s (one alone: 5.49). Under that load the receive side starts to run
short: `rdu=004C` (the chip found no free receive buffer 76 times) and `rxfifo-overflow=0005`.

* RTL8821CE: 64 receive buffers instead of 32 (rtw88 uses 512; the DMA pool is 18 chunks of 64 KB).
* Status: `DMAPOOL free bytes per chunk` after the `MIXED32` line, to see how much of the DMA pool is left.

## 0.0.14 "dev" (2026-12-04)

* MSI through ACPI.PSD and Resource Manager registration, from the iwlwifi driver (`msi-rm.diff`): the card gets a
  message-signalled interrupt vector of its own (no sharing of the legacy line with other devices, no spurious
  interrupts for ours), installed through the same `SetIRQ` path; a refused allocation falls back to the legacy line.
  The driver and adapter are registered with RESMGR$ (name `RTL8821.OS2`). PROTOCOL.INI `MSI = 0` and `RM = 0` turn them
  off. Status: `MSI=<on>/<vector>/stage/attach/rc/...`, `RM=stage/...`, `PIN=` on the `IRQS` line.
* Not tested on hardware. The legacy interrupt line and pin are read once at INIT and kept in the driver, because the PSD
  clears the PCI interrupt line register.

## 0.0.13 "dev" (2026-12-04)

Dave McKenna, 0.0.12 with `netstat`: no packet loss anywhere (TCP out-of-order 0.02%, no retransmissions, no interface or
NDIS drops; the 207 frames between the radio and NDIS are the access point's duplicates). The access point sends about
10 frames (15 KB) per aggregate, one every 2.8 ms, with the air busy about 18% of the time. Where those 2.8 ms go is
unknown, so:

* New status line `LATUS`: the time from the first interrupt to the context hook run, and the hook run time, in
  microseconds (average and longest), measured with the processor's time-stamp counter (`ticks/ms` is its calibration,
  from two hook runs 200 ms to 1 s apart). The old `LAT` line counts whole milliseconds.

## 0.0.12 "dev" (2026-12-03)

Mixed 16/32-bit build (RTL8821.OS2), Dave McKenna: 5 GHz 5.34 MB/s, 2.4 GHz 2.61 MB/s.

* New status line `NDISIND`: frames the NDIS indication path dropped (busy, indications off), indication timeouts,
  re-entries, the deepest receive queue, context hook runs and the longest hook. These counters existed but were not
  shown; a dropped frame costs TCP a retransmission, which at a few milliseconds of round trip is a large share of the
  speed.
* `RXRATE bw20/40/80` now reads the bandwidth from the PHY status (rtw88 `query_phy_status_page1`) instead of the receive
  descriptor, which always said 20 MHz.

## 0.0.11 "dev" (2026-11-30)

Dave McKenna, 0.0.10: block-ack refusals are gone but the speed did not change (3.08 MB/s on 5 GHz, 2.19 on 2.4 GHz; two
downloads at once add up to only 3.5 MB/s; wired 26.8 MB/s). The driver joined every access point at 20 MHz, one stream,
so MCS 7 / 72 Mbit/s was the ceiling.

* RTL8821CE: 40 MHz (HT) and 80 MHz (VHT) channels. The station already negotiated them (as in the iwlwifi driver); the
  back end now follows rtw88's `rtw_set_channel` for them: primary channel place, ADC clock, RX sub-band, RF 0x18 bandwidth,
  MAC data sub-channel and RF mode, RX FIR. A join still happens on the primary channel at 20 MHz and the radio switches to
  the AP's width when the association is complete; scans and a new join go back to 20 MHz. `MAXWIDTH = 20` in PROTOCOL.INI
  turns it off.
* Status: `PHY ... width=` (0 20, 1 40, 2 80 MHz); `RXRATE` has `mcs8-15`, `vht` and `bw20/40/80` (frames received by
  channel width). Not tested on hardware yet. Transmit still uses legacy rates, so uploads are not faster.

## 0.0.10 "dev" (2026-11-29)

Dave McKenna, 0.0.9: 5 GHz 2.94 MB/s, 2.4 GHz 2.02 MB/s; the widget now joins 5 GHz by itself (band preference works).
The new `RXRATE` line is clean (no FIFO overflows, no CRC errors, most frames MCS 7 and MCS 4-6), so the radio is not the
limit. The `BA` line shows the AP's block-ack requests being refused (`refused=1F`/`14`, all "no session"): the driver
held only 2 receive aggregation sessions, and an AP that asks for more TIDs then sends single frames.

* 4 receive block-ack sessions instead of 2.
* `BA` status line: `bufs=` (reorder buffers obtained), `refusedtids=` (bit mask of the TIDs refused), `lastpar=`.

## 0.0.9 "dev" (2026-11-29)

Both bands work (RTL8821CE, Dave McKenna, 0.0.6; the widget chose 2.4 GHz, 5 GHz was reached by another way): `wget` 3.07
MB/s on channel 9 and 3.29 MB/s on channel 36 (HT20, one stream: the AP sent at MCS 7, 72 Mbit/s, so about 26 Mbit/s of the
possible ~55 arrives). The same speed on both bands points away from the radio.

* New status line `RXRATE`: the data frames from the AP by rate class (CCK, OFDM, MCS 0-3, 4-6, 7, 8+), the longest frame
  and the chip's receive / transmit FIFO overflow counts. It shows whether the AP slows down (our acknowledgements not
  heard) or the chip drops frames, against a limit in the host.

## 0.0.8 "dev" (2026-11-29)

5 GHz joins. The driver already joined on 5 GHz (channel 36, handshake and keys complete, 0.0.5 report), but every later
test went to 2.4 GHz, because the join took the strongest access point of the SSID whichever band it was on.

* **Band preference** (shared station code, both drivers): a 5 GHz access point of the wanted SSID wins when its signal is
  -65 dBm or better (a small preference down to -75 dBm), as in the RTL8821AU driver. If a join on 5 GHz fails (no
  answer, refused), the next attempt falls back to 2.4 GHz and the preference comes back after it. New `PROTOCOL.INI`
  option `BAND = AUTO | 5 | 2.4` (only 5 GHz access points / only 2.4 GHz ones); the status text has a `BAND` line.
* RTL8821CE: the response (ACK) rate set follows the band as in rtw88 (OFDM 6 / 12 / 24 Mbit/s on 5 GHz,
  `RRSR_INIT_5G`); 2.4 GHz keeps the table's value.
* Scans stay 170 ms on the passive (DFS) channels 52-144, where nothing may be sent and a beacon every 102 ms must be
  caught (110 ms before).
* Checked and left as is: the 5 GHz channel switch, RF and BB settings, channel groups and transmit power offsets of the
  RTL8821CE against rtw88 (the eFuse path layout is 42 bytes per path; 5 GHz bases at 0x22, differences at 0x30).

## 0.0.7 "dev" (2026-11-29)

**First working connection** (RTL8821CE, Dave McKenna, 0.0.6): the radio joins "mchome" (channel 9, 2.4 GHz, HT20), the
status text confirms the 0.0.6 diagnosis (it connected with the made-up placeholder address, `MAC=02:4C:BA:40:4F:49`), and
`wget` ran at 3.07 MB/s with receive aggregation in use (`BA sessions=2`).

* A firmware copy while the adapter is already running (the script that does the copy runs again, e.g. `B4TCP.CMD` at a
  TCP/IP restart) is ignored without touching the stored image: before, it marked the stored image "missing", so a later
  restart of the adapter had no firmware. A new image written after a failed start now retries the start (before: only
  `echo up` did).

## 0.0.6 "dev" (2026-11-28)

Fourth report from Dave McKenna (RTL8821CE, 0.0.5): the driver joins "mchome" on channel 36, completes the handshake
(the event log shows msg1, msg2, msg3, msg4 and the keys within a second), receives over a thousand frames, and gets a DHCP
lease after about three minutes - but cannot ping the router.

* **Cause found: two different MAC addresses.** The NDIS table's default address is all zeros. When TCP/IP binds before the
  firmware has been copied in (STARTUP.CMD order, no `NETADDRESS` in PROTOCOL.INI) it keeps that address, and the driver then
  overwrote the radio's address with the card's real one (`MAC=D8:C0:A6:E7:6A:7F (adapter)`) - which the stack never learns.
  The handshake worked because the supplicant builds its frames from the adapter's address; every frame from the IP
  stack (ARP, DHCP, ICMP) went out with the stack's own source address, which the access point does not know.
  Both drivers had it (the pattern came from the iwlwifi driver, whose install notes work around it with `IWLMAC.CMD`).
* INIT now gives the stack a usable address when PROTOCOL.INI has none: locally administered (`02:xx:xx:xx:xx:xx`),
  computed from the adapter's PCI identity and location, so it is the same at every boot.
* `hw_up` adopts the adapter's own address only when the stack has not bound yet (the firmware arrived before NETBIND, or
  `NETADDRESS` is set); otherwise the radio uses the address the stack holds. The status text says which:
  `MAC=... (placeholder: the stack bound before the firmware)`. For the adapter's real address on the air, run
  `RTWMAC.CMD` once (it writes `NETADDRESS`), or copy the firmware before NETBIND.

## 0.0.5 "dev" (2026-11-28)

Third report from Dave McKenna (RTL8821CE, 0.0.4): the firmware is taken (`first=FE00 head=2188 kind=1`, 3 blocks),
runs (`MCUFW=...C078`), the eFuse is read (MAC D8:C0:A6:E7:6A:7F), 17 networks are found, and a join to "mchome" got as far
as authentication, association (AID 2), the 4-way handshake and both keys installed (`keys p/g=1/1`), 20 frames
delivered to the protocol stack - and then the link was gone (`LINK=none`) with no deauthentication from the AP.

* New event log (`EV` lines of the status text): the last 24 link events with the time in ms - join start / result, every
  leave and who asked for it (host: SSID empty, random "disconnect" SSID, DISASSOCIATE, SSID set while joined; AP:
  deauthentication or disassociation with its reason code; the driver's own beacon timeout), keys added / removed,
  EAPOL received / sent, data frames that could not be sent. Codes are listed in `wlan/wlan.h`.
* Link supervision counts data frames from the AP as well as beacons (the beacon filter of the chip in the joined state
  is one of the things not verified yet).
* Both drivers print the log (it is in the shared station code).

## 0.0.4 "dev" (2026-11-28)

Second report from Dave McKenna (RTL8821CE, 0.0.3): the driver loads and prints its boot lines, `\DEV\WRND32$` exists,
but after the STARTUP.CMD firmware copy the status text still said `FWFILE ... LEN=00000000 missing`, `STATE=0000 DOWN`:
the firmware was not taken, so the chip was never started and every association failed ("adapter not ready").

* New status line `WRITE streams= closed= writes= first= head= kind= err= rc= blocks=`: how many writes to the device
  there were, the size of the first one, its first four bytes, how the driver classified it (1 firmware, 3 text) and
  why a firmware upload failed (`rc`: 1 file over 4 MB, 2 no DMA memory, 3 no selector).
* A write is taken as a firmware image after two signature bytes (RTL8821CE `21 88`, RTL8821AE `01 21`) instead of 32:
  a write to a device can be split at a page boundary, and a short first piece made the whole file count as text.
  This is the one cause found by reading the code; the new line will show whether it was the one.

## 0.0.3 "dev" (2026-11-28)

First hardware report (RTL8821CE, Dave McKenna): the RTL8821CE driver loaded silently - no boot message even with /V -
and `\DEV\WRND32$` did not exist; the RTL8821AE driver correctly refused the card and named the right driver.

* Both drivers now print what INIT found without /V: the PCI id, bus / device / function, IRQ and the register BAR,
  and a closing "ready" or "NDIS MAC not registered" line, so a silent boot can be told apart from a driver that did
  not load. (The cause of the silent boot is not known yet; see the README section "If nothing happens at boot".)
* Install examples are split per driver (`STARTUP.AE.CMD.example` / `STARTUP.CE.CMD.example`, `PROTOCOL.INI.AE.example`
  / `.CE.example`); the combined STARTUP example had the RTL8821AE firmware line active, which is wrong for a CE card.

## 0.0.2 "dev" (2026-11-27)

A second driver from the same tree: **RTL8821CE.OS2** for Realtek RTL8821CE cards (PCI `10EC:C821`, `10EC:B821`), a
different chip from the RTL8821AE (Linux drives it with rtw88).

* New back end `src/rtw88/` behind the same `wlan/hw.h`, ported from Linux rtw88: power sequences, firmware download
  (reserved page through the beacon queue, then the DDMA engine into DMEM / IMEM / EMEM), FIFO pages, auto LLT, H2C
  queue, `rtw8821c_mac_init`, eFuse, register tables (two board variants, `tools/gen_tbl88.py`), 20 MHz channel switch,
  eFuse transmit power, firmware IQK, Bluetooth coexistence in "WiFi only" mode, buffer-descriptor rings (BE,
  management, H2C, beacon, RX), 8-word CAM keys with default-key search, port 0 registers, media status H2C.
* `RTL8821CE.FW` = linux-firmware `rtw88/rtw8821c_fw.bin`; `install/RTL8821CE.NIF`; `RTWMAC.CMD` finds the section of
  whichever driver is loaded.
* `os2/drv.h` names the driver by build (`-dR88`); `src/Makefile` and `build.cmd` build both drivers.
* Both drivers build without warnings; **neither has been tried on hardware yet**.

## 0.0.1 "dev" (2026-11-27)

First version: a driver for Realtek RTL8821AE PCI Express cards (`10EC:8821`).

* The OS/2 side (PCI configuration, BAR mapping, interrupt and context hook, DMA memory, NDIS MAC, GenMAC OIDs,
  status and debug channel) and the chip-independent station (scan table, join, WPA2 keys, EAPOL, Ethernet <-> 802.11,
  Block Ack reorder buffer) come from the iwlwifi OS/2 driver (psmedley/iwlwifi). `pci.c` maps the BAR the back end
  names (the RTL8821AE has its registers in BAR2) and `lib.asm` gained 8- and 16-bit MMIO.
* The chip layer is the RTL8821AU driver's (OS2World/DRV-NET-RTLUSBWifi: power-on, LLT, firmware download, MAC / BB /
  AGC / RF tables, band and channel, 5 GHz transmit power, eFuse, firmware IQ calibration, receiver gain, CAM keys, the
  TX descriptor, the RX status, the rate ladder), with the PCIe parts from Linux rtlwifi `rtl8821ae`: the power sequence
  for the PCIe interface, the DMA descriptor rings and their registers, the interrupt registers, the MAC set-up of
  `_rtl8821ae_init_mac` / `_rtl8821ae_hw_configure`, the eFuse MAC address at 0xD0.
* Firmware: `RTL8821AE.FW` = linux-firmware `rtlwifi/rtl8821aefw_29.bin` (redistributable, licence alongside);
  `RTL8821AU.FW` is accepted too.
* 20 MHz, one stream, HT / WMM client, receive A-MPDU; no transmit aggregation or power save.
* Builds (Open Watcom 2.0 + NASM, on OS/2 or cross on Linux) without warnings; **not yet tried on hardware**.
