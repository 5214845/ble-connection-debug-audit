# Observed Behavior and Evidence Boundaries

## Run 4
- The desktop application can connect.
- After the device has been running for a while, the desktop application disconnects.
- Run 4 therefore does not establish that the long-running disconnect is fixed.

## Run 5
- A second host can see the advertisement but may fail to connect, with a PIN/key error.
- After the board is power-cycled, another host can connect.
- The desktop connection also disconnects after running for a while; pressing keys does not restore it, and power-cycling is required.

## Source facts
- Run 5 changes the connection-filter configuration in `BleTransport::updateAdvertising_()` to force the filter off.
- Run 4 derives the filter setting from pairing mode and the selected peer address.
- This source change affects connection filtering; it does not, by itself, disable NimBLE security authentication or erase bonds.
- The shared integration files are the same between the two recorded commits.

## Unknowns
- Whether the long-running disconnect is initiated by the peripheral, the desktop host, or a supervision timeout.
- The exact HCI disconnect reason and whether identity and OTA peer addresses differ.
- Whether the failed second-host attempt is rejected by application logic, fails SMP pairing/encryption, or fails before GATT connection.
- Whether advertising restarts and remains connectable after each disconnect.

A device appearing in a scan proves only that an advertisement was observed. It does not prove that a connection was accepted, security completed, GATT services were discovered, or notifications were subscribed.
