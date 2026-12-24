# Networking and security (Member 2)

## Setup after cloning

Needs Docker Desktop, VS Code with PlatformIO and Wokwi, and OpenSSL (included with Git for Windows).
Run from the repository root:

    python scripts/make_certs.py
    docker run -d --name mosq -p 8883:8883 -v "%cd%\broker:/mosquitto/config" eclipse-mosquitto:2
    pio run -e indoor -e outdoor

`%cd%` is for Windows Command Prompt. After a reboot, use `docker start mosq`.
Each person generates their own certificates. Never commit or share `*.key` or `src/certs.h`.

## Design

ESP32 (Wokwi Wi-Fi) → Wokwi gateway → Mosquitto on port 8883 (TLS 1.2, client certificate required).
The certificate name (CN) is used as the MQTT username.

## Topics and access rules

The rules live in `broker/acl`.

| Topic | Publisher | Reader | Retained |
|---|---|---|---|
| `aq/z1/{role}/{node}/telemetry` | that node | monitor; indoor node reads outdoor ones | no |
| `aq/z1/indoor/in-z1-01/state` | indoor node | monitor | yes |
| `aq/z1/{role}/{node}/status` | that node (`online`, `offline` by Last Will) | monitor | yes |
| `aq/z1/indoor/in-z1-01/cmd` | monitor | indoor node | no |
| `aq/z1/forecast` | no rule yet | nodes | yes |

## Reliability

- Publishing uses QoS 1, so delivery is at least once. Consumers should detect duplicates by `node`, `seq` and `ts`.
- Unacknowledged messages stay in a 20-message RAM buffer, about 200 s of telemetry.
- Reconnect delay doubles from 1 s to a maximum of 30 s.

## Test results

| Test | Result |
|---|---|
| Client without certificate | Rejected (`peer did not return a certificate`) |
| Outdoor certificate publishes an indoor command | Rejected (`Not authorized`) |
| Monitor sends `{"cmd":"high"}` | Received; purifier entered MANUAL, fan 3 |
| Stop outdoor node (mTLS on) | `status offline` published |
| Broker outage, outdoor node (mTLS on) | `seq` 20 to 100 delivered without gaps |
| Broker outage, indoor node (before mTLS) | 15 buffered readings delivered |

## Known limits

- No 6LoWPAN. The ESP32 here uses simulated Wi-Fi.
- Indoor and outdoor nodes have not been run at the same time, but the indoor node did receive a reading injected with the outdoor certificate.
- The buffer is lost on reboot, and the oldest readings are overwritten when it fills.
- The core 0 idle watchdog is off during connection, because the TLS handshake triggered it in Wokwi.
- The private key is compiled into the firmware and can be extracted from it.
- Certificates last 365 days. There is no revocation or renewal process.
- Access rules cover zone z1 only. The backend and forecaster need their own certificates and rules.

## Simulated gateway

`gateway/sim_node.py` sends 10-byte UDP frames to `gateway/gateway.py`, which publishes them as `out-z1-02` over mTLS. It shows the gateway's translation role. It is not real 6LoWPAN: there is no 802.15.4 radio, IPv6 or header compression, and the UDP link is not encrypted.
