Current Binary Integration (2026-11-25)

- Target is BL618DG B0 AP with `examples/pmu/wl_ble_lp`.
- The APP owns the period and next RTC deadline. Standard HCI commands
  enable and disable the directed advertising session. The Controller
  manages each window and LPFW sends successive windows while the APP
  sleeps. On CONNECT_IND, LPFW retains the received request and wakes the
  APP. Its controller schedules the connection using the original RX timing.
  A directed window timeout (-4) or hardware error (-7) wakes the APP.
  The APP reports the fault and keeps the activity reserved until controller reset.
  The demo defaults to a 10000 ms period and a 45000 us window.
- Use SYS ABI 32 (Gerrit 12632) and the Bluetooth Controller handoff
  (Gerrit 12633). The SDK blestack also needs Gerrit 12341 to release
  the Host timer when directed advertising stops without a connection.
- SYS change 12632 uses the PDS timer for the first directed window and
  keeps the HBN RTC compare available for the APP deadline.
- After a directed window, LPFW advances the RTC target by one period
  and programs the radio to sleep for the time remaining until that target.
  The BLE task selects the earlier of the directed window and any pending
  Controller maintenance deadline. It applies the RTC ppm correction to
  the remaining time and schedules an immediate wake if the deadline is due.
  If the APP returns earlier, it calls `btble_controller_directed_request_wakeup()`
  from Controller change 12633 before reclaiming the advertising reservation.
- The bundled LPFW was rebuilt on SDK base `d76428a8` with Bouffalo GCC
  14.3.0 (`riscv64-unknown-elf-`). Its size is 49920 bytes. SHA256 is
  `172312db4af5c43a00a42ef4c0a518bae88a36f9a03bdd880656f48c0cbaa79f`.
- With LPFW `0f2d393b` on COM28, a 10 s directed advertising period, and a 23.5 s APP timer, Controller
  alarms set for 14.5 s, 16.5 s and 21.5 s fired 9.185 ms, 15.198 ms
  and 19.226 ms late, respectively. Each callback ran once.

Build LPFW from `examples/pmu/lp_fw/bl618dg`.

    make CHIP=bl618dg BOARD=bl618dg_lpfw_board CPU_ID=ap CPU_MODEL=b0 MAKE_LPFW=y LOG_SEL=2 CONFIG_ROMAPI=y CROSS_COMPILE=riscv64-unknown-elf- BUILD_DIR=build_ble_directed

Copy `build_ble_directed/build_out/lp_fw_bl618dg_ap.bin` to
`tools/lpfw/bin/bl618dg_lp_fw.bin`, then build the APP from
`examples/pmu/wl_ble_lp`.

    make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap CPU_MODEL=b0 CONFIG_BLE_ENABLE=y CONFIG_ROMAPI=y CROSS_COMPILE=riscv64-unknown-elf- BUILD_DIR=build_ble_directed

With image `e3764a10` on COM28, consecutive 6 s, 6 s and 20 s APP timers returned
in 6.005 s, 6.005 s and 20.006 s. LPFW completed 0, 1 and 2 windows,
respectively, with zero losses. A separate 31.5 s run completed three
windows. Windows also connected through LPFW and read the GAP name and
appearance. Two 6 s runs of ordinary advertising completed 29 events each.

LPFW applies the ISOCNT sleep correction on every BLE controller wake.
Ordinary and directed advertising use the same event classification. On
COM28 with image `dc57d791`, both passed a connection request from LPFW to the APP. Windows
read the GAP name and appearance on each connection.

With image `a9e20aa3`, across 6 s PDS tests on COM28, the measured BTS and slot-clock increments
differed by 0.12–0.61 ms in ordinary advertising and 1.22–1.71 ms
while connected. Two connected PDS cycles preserved the link and five
GATT name reads succeeded after each. Three 10 s / 45 ms directed windows
completed with zero misses and Windows observed directed advertising.

With the previous image (`61523f48`), 6 s and 11.1 s APP
timers returned after zero and one LPFW window respectively. With a 1 s
period and a 45 ms window, six timers due near a window all returned to
the APP. Each session stopped successfully with zero lost or missed
windows. Windows observed directed advertising.

With the previous image (SHA256 prefix `0d2028d9`), three 6 s
timer runs reported 114–115 ms of APP active time (previously 13 ms
before the first window). After an early return, a stop command
completed in 33 ms. In one directed session, consecutive 6 s, 6 s and
20 s sleeps completed 0, 1 and 2 LPFW windows with no misses. Windows
observed directed advertising and, in a separate connection test, read
the GAP name and appearance after LPFW handed the connection to the APP.
Ordinary advertising completed 29 events in each of two 6 s sleeps with
zero losses, and directed advertising restarted after stopping it.

With the previous image (SHA256 prefix `1c34e71c`), a 6 s APP deadline
returned before the first 10 s directed window. In four separate 11.1 s sleeps, LPFW completed one window each
with zero missed windows. Windows observed two of these four windows.
LPFW handled
three 10 s / 45 ms directed windows during a 30.5 s sleep with zero
missed windows. Windows observed directed advertising from the DUT.
After switching to 200 ms ordinary advertising, two consecutive 6 s
sleeps completed 29 and 30 advertising events with zero losses. Directed
advertising restarted successfully after ordinary advertising stopped.
With the previous 50368-byte image on the same SDK base, across three
consecutive directed connections, LPFW handed CONNECT_IND
back to the APP and Windows read the GAP name and appearance each time.
A connection established through ordinary advertising stayed up through
two 6 s PDS tests. Windows read the device name five times after each.

Historical validation on SDK base `715e7460` used the ABI 32 handoff and the
separate Host timer fix for unconnected advertising exits. COM28 ran
for 4 h 44 min with a 10 s period and a 45 ms window. LPFW handled
1704 of 1706 windows and the APP handled two. The missed-window count
remained zero. Windows verified directed connections and GATT reads.

TX power and active LDOSOC use SDK defaults.

Historical Release Metadata: 2026-10-23

Release Date: 2026-10-23
Release Author: whuan
Git Commit Version: dc95dd702df08cd2fd5f21602694d14aab1853dd

Submodule Information:
-3bc6321603b0ab07c39ebdbe6ad1c65e0f4beb45 ../../../../components/crypto/mbedtls/mbedtls
-4c3acca7109deb4dca6956dd5f3ceaf0947dee58 ../../../../components/crypto/mbedtls/mbedtls_v3
-8a1758f6f0d659d21701db966059e69cd9897b12 ../../../../components/fs
-b6edf14d79d23ba6974e56730b0f936177cac782 ../../../../components/graphics
-8431fe111a8d0f09a463a8d1f3eb42a7de753892 ../../../../components/ipc/libmetal/libmetal
-05bfa4d771d42132a585fa322498d369232216ec ../../../../components/ipc/open-amp/open-amp
-e7f98d6324f3f3878d2ee5d6265bed609e62c174 ../../../../components/multimedia
-d53624f592fc3be7a2d9c16920330650f68874fa ../../../../components/net/lwip/lwip
-9124bfbb188994882489b6020982f7b1308f79e7 ../../../../components/net/netbus/atmodule
-8d7374a3ffa44812590b0f75b36498f8dff0a0f9 ../../../../components/net/netbus/host_router
-47765b8917a01ff6e2bfbab891f151291b63e028 ../../../../components/net/nethub/host_linux
-a5c3e0808e3dc188c49e75b5fe482459c29447da ../../../../components/usb/cherryusb
-ab3e6d96e00da02beee1372f00d3f53811c8c48e ../../../../components/wireless/bl3141_drv
-e4d0f519c96703e40f8a341e3d0ab45e3aa436dd ../../../../components/wireless/bluetooth
-0dc5f1307c5993383b058bae0848583e6d2dbcba ../../../../components/wireless/lmac154
-86fd9436447caa1c8d0c0ae51eb649bb795d5d64 ../../../../components/wireless/macsw
-f15f28f97477c5e60e685ca33d1711ac321e1d1c ../../../../components/wireless/matter/mfd
-37990b5c2a0265f7c5f793bb97869b16d30411d4 ../../../../components/wireless/thread
-820badeede80b2f95c271b0446af4725f8edcc0a ../../../../components/wireless/wifi4/firmware
-558df9c7539a7699d34fc4b0c4d71af74ca1129a ../../../../components/wireless/wifi4/manager
-00dfd793126c49b0ea5aff23283875291aa660fe ../../../../components/wireless/wifi6
-d2b7a9e423805995bb99ecd64b44df0687bfe027 ../../../../components/wireless/wl80211
-17b4b0c515858338b8ac46ad6f8e7419480a4597 ../../../../components/wireless/wlan/linux_driver
-84ce1ab9070ece27a0599a93a56d80be7ff4ef93 ../../../../components/wireless/wlan/wlan_mac
-f1ddbc3714305080c3d4f43401be972a52bec071 ../../../../components/wireless/zigbee
-911501a52fe09e454b95c6236678e338eb138e36 ../../../../drivers/lhal
-25ffb329a3b97c5d4fc79d66c60e0b988882d996 ../../../../drivers/soc/bl602/phyrf
-1d253d273aa044ec80c3b0a0f17a7a6f0a0531e1 ../../../../drivers/soc/bl602/std
-450aef3d18fe1eb9333f833f9e3cde8ba056e3a3 ../../../../drivers/soc/bl616/phyrf
-7a68447cd346187d13b0de287e316c826eaaf6e1 ../../../../drivers/soc/bl616/std
-216bdf53aca8dce7989c51d0f3ca9d0b4642cbc3 ../../../../drivers/soc/bl616cl/phyrf
-366ff34dce5b652d7b761bd3c740cc2bfe264677 ../../../../drivers/soc/bl616cl/std
-bd10e387618e4f91d2c7ca5b643e86743917c42f ../../../../drivers/soc/bl618dg/phyrf
-2e04e7f418d047bf803468fc953fdf72058a9ac9 ../../../../drivers/soc/bl618dg/std
-712e35f8da9fc43c920cd0259a04ed9a78276d01 ../../../../drivers/soc/bl702/phyrf
-0eb29ac433b54e2c55fdf99f29cc036982f6e1d2 ../../../../drivers/soc/bl702/std
-89a6a4072e1f48b1d245deced6c0cd44f65b77fb ../../../../drivers/soc/bl702l/phyrf
-e5a4a460bfbea8036dc9638e7b371ebaed69827b ../../../../drivers/soc/bl702l/std
-1297ba7d0d257be5ffeaaced0612bc114d204fee ../../../../drivers/sys
-3a2c64f662b1c6d74302326645ad41a41f810684 ../../../../tools/autotest
-14fcd4a6c694825bb04d3dc943ab6fa2c3daaca3 ../../../../tools/bflb_tools

Validation Baseline:
- Target: BL618DG B0
- Build command: make CHIP=bl618dg BOARD=bl618dg_lpfw_board CPU_ID=ap CPU_MODEL=b0 MAKE_LPFW=y LOG_SEL=2 CONFIG_ROMAPI=y
- LPFW binary: lpfw_bin/bl618dg_lp_fw.bin
- Binary size: 48960 bytes
- SHA256: cf486b4a35f088b54494180a31029ad491981cb0a06158ff963e4a0bffd3c425
- Link memory: check build output and build/build_out/lp_fw_bl618dg_ap.map
- Sync target: tools/lpfw/bin/bl618dg_lp_fw.bin
- Consumer app: examples/pmu/wl_lp
- App build command: make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap CPU_MODEL=b0

Board validation still needs to record boot logs, PDS entry, wakeup logs, Wi-Fi low-power RX behavior, stress result, and current measurement.
