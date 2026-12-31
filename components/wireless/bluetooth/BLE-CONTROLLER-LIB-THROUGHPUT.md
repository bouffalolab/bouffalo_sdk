# BLE Throughput by Chip and Controller Library

## Measured throughput

| Sender chip | Sender Controller library | Sender LE TX buffers | Receiver chip and Controller library | PHY | 30 ms (kbit/s) | 100 ms (kbit/s) |
| --- | --- | ---: | --- | --- | ---: | ---: |
| BL616 | `ble1m0s1bredr0` | 4 | BL616 `ble1m10s1bredr0` | LE 1M | 716 | 761 |
| BL616 | `ble1m0s1bredr0` | 4 | BL616 `ble1m10s1bredr0` | LE 2M | 1,208 | 1,367 |
| BL616 | `ble1m10s1bredr0` | 10 | BL616 `ble1m10s1bredr0` | LE 1M | 716 | 761 |
| BL616 | `ble1m10s1bredr0` | 10 | BL616 `ble1m10s1bredr0` | LE 2M | 1,179 | 1,367 |
| BL616CL | `m10s1` | 10 | BL618DG `ble1m10s1bredr0` | LE 1M | 716 | 761 |
| BL616CL | `m10s1` | 10 | BL618DG `ble1m10s1bredr0` | LE 2M | 1,226 | 1,338 |
| BL618DG | `ble1m10s1bredr0` | 10 | BL616CL `m10s1` | LE 1M | 716 | 761 |
| BL618DG | `ble1m10s1bredr0` | 10 | BL616CL `m10s1` | LE 2M | 1,206 | 1,336 |

## Test setup and reporting

- Each test used one connection, Peripheral latency 0, the same LE PHY in both directions, ATT_MTU 247, and a 244-octet ATT Handle Value Notification value. The Peripheral sent Notifications to the Central.
- The BL616CL and BL618DG results were measured using a conducted RF connection. Both boards were configured for 0 dBm and requested a 251-octet Link Layer data length. The boards exchanged Central and Peripheral roles to reverse the traffic direction. The BL616CL `m10s1` firmware used the shorter connection event limit when both PHY directions were LE 2M. The earlier BL616 results were measured over the air with a 251-octet Link Layer data length.
- To reproduce the measurements, use a conducted RF setup or place both boards in an RF shield box. In a shield box, keep the board spacing and antenna orientation fixed. Use the library pair and connection parameters listed for the result you want to reproduce.
- Throughput counts the Notification value bytes received by the Central. BL616 results use the highest qualifying five-second window across three 30-second trials per setting. Automated conducted results use the same window criterion in a 30-second trial per setting. Each of the five one-second rates must be within ±5% of the window rate. The BL618DG LE 2M / 100 ms value comes from a manual conducted test.

## Controller TX buffers and single-connection throughput

A TX buffer holds one outstanding Host-to-Controller ACL packet. When the peer's Link Layer acknowledges the last fragment, the Controller frees the buffer and reports an HCI Number Of Completed Packets event. The Host gets a transmit credit back and can submit another ACL packet while the same connection event is still open. A two-buffer pool can keep packets available throughout an event if the Host refills the queue before it empties.

On LE 1M, the tested sender libraries on BL616, BL616CL, and BL618DG reached about 716 kbit/s at 30 ms and 761 kbit/s at 100 ms.

On LE 2M at 100 ms, the BL616 libraries with four and ten TX buffers both reached 1,367 kbit/s, or about 70 Notification values per connection interval on average. In the conducted tests with ten-buffer libraries, BL616CL reached 1,338 kbit/s as the sender and BL618DG reached 1,336 kbit/s as the sender.

For released Controller libraries on the same chip, expect similar single-connection BLE throughput when the PHY, data length, connection interval, and usable event time match and the Host keeps the queue supplied. Additional TX buffers give the Host more time to refill the queue and provide capacity for concurrent connections.

## Airtime and connection interval

At ATT_MTU 247, a Notification uses 3 octets for its opcode and attribute handle, leaving 244 octets for its value. Adding the 4-octet L2CAP Basic Header gives 251 octets, which fit in one Link Layer Data PDU with a 251-octet payload. [Bluetooth Core Specification v5.4, Vol 3, Part F, Attribute Protocol](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/host/attribute-protocol--att-.html) · [Vol 3, Part A, Logical Link Control and Adaptation Protocol](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/host/logical-link-control-and-adaptation-protocol-specification.html)

For a continuous one-way stream, each exchange consists of a data PDU, an empty Data PDU carrying the Link Layer acknowledgment in NESN, and two 150 µs inter-frame spaces. The table assumes an unencrypted link, queued data, and no retransmissions or gaps at connection-event boundaries. It divides the 244-octet Notification value by the airtime of one exchange. [Bluetooth Core Specification v5.4, Vol 6, Part B, §§2.1, 4.1.1 and 4.5.9](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/low-energy-controller/link-layer-specification.html)

| PHY | Data PDU airtime with 251-octet payload | Empty PDU airtime | Two inter-frame spaces | Total per Notification | Ideal value throughput |
| --- | ---: | ---: | ---: | ---: | ---: |
| LE 1M | 2,088 µs | 80 µs | 300 µs | 2,468 µs | 790.9 kbit/s |
| LE 2M | 1,048 µs | 44 µs | 300 µs | 1,392 µs | 1,402.3 kbit/s |

The connection interval sets the spacing between event anchors. The 30 ms setting exercises more frequent events, while 100 ms gives the Controller more time to exchange packets per event when its event limit allows. The Controller's event limit, packet availability, and retransmissions determine how much of each interval carries data. At 100 ms, both BL616 libraries reached about 96% of the ideal LE 1M throughput and 98% of the ideal LE 2M throughput. [Bluetooth Core Specification v5.4, Vol 6, Part B, §§4.5.1 and 4.5.6](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/low-energy-controller/link-layer-specification.html)
