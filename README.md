# Deye ESP32 Bridge — Multi-Pack Seplos V2 / V16 (10E)

[![ESPHome](https://img.shields.io/badge/ESPHome-2026.12.2%2B-blue)](https://esphome.io/)
[![Platform](https://img.shields.io/badge/platform-ESP32%20%2F%20ESP--IDF-informational)](https://esphome.io/components/esp32.html)

This repository contains an ESPHome configuration for a **Deye SUN-12K-SG04LP3** hybrid inverter combined with **multiple Seplos V2 / V16 (10E) battery packs**.

It solves three jobs at once:

1. Reads the Deye inverter over **Modbus RTU (RS485)**.
2. Reads **every Seplos battery pack individually** over a shared multi-pack RS485 bus.
3. Exposes measurements, diagnostics and a few convenience controls to Home Assistant and to the built-in ESPHome Web Server.

> **Important:** This is a community project built on the work of several people. Read the [safety notes](#safety-and-disclaimer) before connecting anything to a battery or inverter. Battery systems can be dangerous. Use this at your own risk.

---

## Web Server v3 interface

These screenshots show the built-in ESPHome Web Server v3 (port 80) with this configuration
running on ESPHome 2026.12.2. The interface is split into the custom groups **Akku 1**,
**Akku 2**, **Deye**, **Diagnostics** and **System**, while all configuration controls remain
in the automatic **Configuration** group.

| Configuration | Akku 1 | Akku 2 |
|:---:|:---:|:---:|
| <a href="assets/ui-configuration.png"><img src="assets/ui-configuration.png" width="260" alt="Web Server Configuration group"></a> | <a href="assets/ui-akku1.png"><img src="assets/ui-akku1.png" width="260" alt="Web Server Akku 1 group (Amy-Bat)"></a> | <a href="assets/ui-akku2.png"><img src="assets/ui-akku2.png" width="260" alt="Web Server Akku 2 group (Eel-Bat)"></a> |

| Deye | Diagnostics | System |
|:---:|:---:|:---:|
| <a href="assets/ui-deye.png"><img src="assets/ui-deye.png" width="260" alt="Web Server Deye group"></a> | <a href="assets/ui-diagnostics.png"><img src="assets/ui-diagnostics.png" width="260" alt="Web Server Diagnostics group"></a> | <a href="assets/ui-system.png"><img src="assets/ui-system.png" width="260" alt="Web Server System group"></a> |

---

## Table of Contents

- [Web Server v3 interface](#web-server-v3-interface)
- [1. What this project does](#1-what-this-project-does)
- [2. Beginner concepts](#2-beginner-concepts)
- [3. Why the wiring differs from the original bagges project](#3-why-the-wiring-differs-from-the-original-bagges-project)
- [4. Modified wiring diagram](#4-modified-wiring-diagram)
- [5. Hardware](#5-hardware)
- [Which firmware is most suitable firmware for Seplos 10E working with Deye LV hybrid inverter?](#which-firmware-is-most-suitable-firmware-for-seplos-10e-working-with-deye-lv-hybrid-inverter)
- [6. Repository layout and software architecture](#6-repository-layout-and-software-architecture)
- [7. Getting started](#7-getting-started)
- [8. Configuration reference](#8-configuration-reference)
- [9. Additional ESP32 bridge features (“tweaks”)](#9-additional-esp32-bridge-features-tweaks)
- [10. Deye entity reference](#10-deye-entity-reference)
- [11. Seplos pack entity reference](#11-seplos-pack-entity-reference)
- [12. System and device entities](#12-system-and-device-entities)
- [13. Web Server v3, groups and icons](#13-web-server-v3-groups-and-icons)
- [14. Troubleshooting](#14-troubleshooting)
- [15. Credits and disclaimer](#15-credits-and-disclaimer)

---

## 1. What this project does

- **Deye inverter telemetry and control** via Modbus RTU on the Deye BMS/RS485 port.
- **Per-pack Seplos telemetry** (cell voltages, temperatures, current, power, capacity, SoC, SOH, …) for two packs out of the box:
  - **Amy-Bat** (`batterypack0`, Modbus address `0x00`, master)
  - **Eel-Bat** (`batterypack1`, Modbus address `0x01`, slave 1)
- **Seplos alarm and warning decoding**:
  - binary diagnostics (`warning`, `protection`, `system_fault`, per-topic protections, charging/discharging, balancing, online state)
  - readable text diagnostics (`errors`, `warning`, `protection`, `system_fault`)
  - raw bitmask diagnostics for advanced troubleshooting
- **Web Server v3** on port 80 with custom sections:
  - **Akku 1** (Amy pack measurements)
  - **Akku 2** (Eel pack measurements)
  - **Deye** (inverter measurements/status)
  - **Diagnostics** (pack diagnostics and Deye warnings/errors)
  - **Configuration** (default group for all `entity_category: config` controls)
  - **System** (ESP32 bridge itself)
- **Home Assistant API** (encrypted) and **OTA updates** (encrypted ESPHome OTA).
- **Robustness features** around Wi-Fi, fallback access point, safe mode, factory reset and an offline-friendly Web UI.

---

## 2. Beginner concepts

If you are new to this topic, these short definitions will help you read the rest of the document.

| Term | Meaning in this project |
|---|---|
| **BMS** | Battery Management System. The electronics inside a battery pack that measures cells and protects the battery. Seplos V2/V16 (“10E”) is the BMS used here. |
| **Master / Slave pack** | In a multi-pack battery, one Seplos pack is configured as master and additional packs as slaves. Each pack needs a different Modbus address, set with DIP switches. |
| **RS485** | A robust, differential two-wire serial bus (`A` and `B`, often also `GND`). Used for Modbus RTU and for the multi-pack Seplos bus. Requires termination at the ends of the bus. |
| **Modbus RTU** | A simple request/response protocol on RS485. The ESP32 is the *master/client* that asks a slave (Deye or Seplos pack) to read or write registers. |
| **Holding register** | A numbered storage location in the inverter/BMS. In this config all Deye Modbus entities use `register_type: holding`. |
| **`U_WORD` / `S_WORD`** | 16-bit unsigned / signed register value. Filters like `multiply: 0.1` convert the raw integer into the real value (e.g. `1234` → `123.4 V`). |
| **`U_DWORD_R`** | 32-bit unsigned value spanning two registers, used for large counters such as total kWh. |
| **CAN** | A separate differential bus used directly between the Deye inverter and the Seplos master for BMS communication. It uses different pins (`4/5`) on the same Seplos RJ45 connector as the multi-pack RS485 bus. The ESP32 does **not** read, decode or route CAN; on the bagges board the CAN RJ45 is only a passive pass-through between Deye BMS CAN and Seplos master CAN. **Do not mix CAN and RS485 pins.** |
| **120 Ω termination** | A resistor at the two physical ends of an RS485 or CAN bus that prevents reflections. For RS485 only the two bus ends should be terminated. |
| **ESPHome** | The firmware framework used to build this device. The YAML files in this repository describe all sensors, controls and automations. |
| **Entity** | One exposed value or control in ESPHome/Home Assistant, for example a sensor, a switch or a number. |
| **`entity_category: config`** | Marks a control as configuration. The Web Server shows these in the default **Configuration** section unless a custom section is assigned. |
| **NVS** | Non-volatile storage on the ESP32 where settings like restored states and Wi-Fi overrides are kept. |
| **Captive portal** | A fallback Wi-Fi access point with a web page used for setup/recovery when normal Wi-Fi is unavailable. |

---

## 3. Why the wiring differs from the original bagges project

The hardware is based on the excellent **bagges/deye-esp32-bridge** board. Originally, that hardware and its software were designed around reading one Seplos BMS/master path over the pack’s normal RS485 port. In a multi-pack battery, however, that normal RS485 port does not give you the individual data of every pack.

**privatecoder** documented how to read each Seplos pack individually over one shared RS485 bus:

- https://github.com/privatecoder/seplos-mqtt-remote-rs485

The key finding is the **Seplos RJ45 “CAN port” pin assignment**. It carries *both* the inverter CAN pair and a multi-pack RS485 bus:

| Seplos RJ45 pin (CAN port) | Signal |
|---|---|
| `1` and `8` | `RS485-B` |
| `2` and `7` | `RS485-A` |
| `3` and `6` | `GND` |
| `4` and `5` | `CAN-H` and `CAN-L` |

This is why the wiring must be adjusted:

1. The **Deye Modbus RS485** connection stays separate and goes to the ESP32’s **Deye RS485 UART** (`TX GPIO17`, `RX GPIO16`).
2. The **multi-pack Seplos RS485 bus** is taken from the **RS485 pins of the packs’ CAN RJ45 ports** (pins `1/8`, `2/7`, `3/6`) and goes to the ESP32’s **Seplos RS485 UART** (`TX GPIO27`, `RX GPIO26`).
3. The **CAN-H/CAN-L pair** (pins `4/5`) is only used for direct inverter↔BMS CAN communication between the Deye and the Seplos master (if you use CAN). The ESP32 never reads or drives CAN. On the bagges board the “BMS CAN” RJ45 is just a passive bridge/pass-through between the Deye BMS connector and the Seplos master CAN port — nothing more. Never connect the RS485 reader to the CAN pair, and never short CAN-H/L together.
4. For multi-pack operation, the packs are connected in parallel/daisy-chain on the multi-pack RS485 bus. With the original Seplos patch cables you often need a **modified splitter/Y-cable** at the master pack to separate the two CAN pins (to the inverter) from the three RS485/GND pins (to the first slave/reader). The privatecoder README has detailed examples for one, two, three and more packs.
5. **Baud rate** is **9600** for multi-pack RS485 operation (a single pack can use 19200 if wired directly to the pack RS485 port, but this repository is configured for multi-pack, so 9600 is used).
6. Configure each pack’s **DIP switches** to a unique address. In this repo:
   - Pack 0 = master = address `0x00`:
     `8..1 = off, off, off, on, off, off, off, off`
   - Pack 1 = slave 1 = address `0x01`:
     `8..1 = off, off, off, off, off, off, off, on`

> The diagram above shows an example with three packs. This repository as shipped configures **two packs** (Amy-Bat at `0x00` and Eel-Bat at `0x01`). Adding a third pack only requires a new `seplos_bms` block and matching entities — see [Adding more packs](#75-adding-more-packs).

---

## 4. Modified wiring diagram

The diagram below is the **wiring sample from privatecoder’s repository**
([source](https://github.com/privatecoder/seplos-mqtt-remote-rs485#wiring-sample)). It shows the
multi-pack wiring with a **two-channel RS485/Modbus gateway** (a Waveshare
ESP32-S3-RS485-2CH in the drawing). Note: the Waveshare ESP32-S3-RS485-2CH has **two
RS485/Modbus channels and no CAN interface** — it is used only for (1) Deye Modbus RS485 and
(2) the Seplos multi-pack RS485 bus (pins `1/8`, `2/7`, `3/6` of each pack’s CAN RJ45). The
CAN pair (`4/5`) remains a separate direct connection between Deye BMS CAN and the Seplos
master CAN and is not read by the gateway. The same bus separation applies to the bagges
hardware.

<p align="center">
  <picture>
    <img src="assets/privatecoder-wiring-multipack-seplos.png" alt="Privatecoder wiring sample for multi-pack Seplos V2 / 10E with Deye inverter and two-channel RS485 gateway" width="100%">
  </picture>
</p>

> Image: privatecoder — https://github.com/privatecoder/seplos-mqtt-remote-rs485#wiring-sample
> (local copy: `assets/privatecoder-wiring-multipack-seplos.png`).

### Example wiring with the original bagges hardware

This is an example of how to wire the **original bagges ESP32 bridge PCB** for multi-pack
Seplos operation. It applies the same privatecoder findings to the bagges board:

- **Yellow** wires: Deye BMS/Modbus RS485 port to the bagges board’s **Deye RS485** RJ45.
- **Magenta / “Baud 9600”** lines: shared multi-pack RS485 bus (pins `1/8` B, `2/7` A,
  `3/6` GND of each pack’s **CAN RJ45**) to the bagges board’s **Seplos RS485** RJ45.
- **Orange “Intra-Pack RS485”** links: inter-pack connection between the Seplos packs.
- **Blue / green** wires: CAN/GND connections; keep CAN-H/CAN-L (`4/5`) separate from the
  RS485 pair (`1/8`, `2/7`).

On the bagges board the **CAN bus RJ45 is only a passive pass-through/bridge** between the
Deye BMS CAN port and the Seplos master CAN port. It contains no CAN transceiver and is not
connected to the ESP32; the ESP32 only reads the two RS485 buses (Deye Modbus and Seplos
multi-pack RS485).

The exact pin assignment and color coding on your board/cables may vary; always verify
against the CAN-port pinout table above and your bagges PCB revision. Do not connect the
normal single-pack RS485 port and this multi-pack bus at the same time.

<p align="center">
  <picture>
    <img src="assets/bagges-wiring-multipack-seplos.png" alt="Example wiring of the original bagges ESP32 bridge PCB for multi-pack Seplos V2 / 10E with Deye inverter" width="100%">
  </picture>
</p>

> Example diagram for the original bagges hardware (provided in this repository as
> `assets/bagges-wiring-multipack-seplos.png`).

### Exact pin summary

| Connection | From | To |
|---|---|---|
| Deye Modbus RS485 | Deye BMS/RS485 RJ45 A/B/GND | ESP32 RS485 #1 (`uartdeye`: TX GPIO17, RX GPIO16) |
| Seplos multi-pack RS485 | Pins `1/8` (B), `2/7` (A), `3/6` (GND) of each Seplos pack’s **CAN RJ45** | ESP32 RS485 #2 (`uartseplos`: TX GPIO27, RX GPIO26) |
| CAN (optional, direct inverter↔BMS only) | Pins `4/5` of the Seplos CAN RJ45 (CAN-H / CAN-L) | Deye BMS CAN directly (via bagges CAN pass-through); **not** connected to the ESP32/Waveshare |
| RS485 termination | 120 Ω at both physical ends of each bus | Deye RS485 bus and Seplos multi-pack RS485 bus separately |

### Important Deye settings

On the Deye inverter set:

- **Advanced Function → Slave**
- **Modbus SN / address: 01**
- **Baud rate: 9600**

The ESP32 uses Modbus controller address `0x01` for the Deye; if the inverter is set to another address, adjust `address:` in `packages/deye_device.yaml`.

---

## 5. Hardware

### Original hardware (bagges)

The hardware is based on:

- https://github.com/bagges/deye-esp32-bridge

It consists of an ESP32 Dev board, two RS485 transceivers, a DC/DC converter and three RJ45 sockets (Deye BMS port, BMS CAN port and BMS RS485 port). Its README explains the board jumpers, power supply options and the original single-pack wiring.

On the bagges board:

- **Deye BMS RJ45 (RJ1)** and **BMS CAN RJ45 (RJ2)** pass the CAN pair straight through as a **passive bridge** (no CAN transceiver on the ESP32 side, no CAN reading by the ESP32).
- The first RS485 transceiver is used for the Deye BMS/RS485 Modbus link (`GPIO17` TX, `GPIO16` RX).
- The second RS485 transceiver is used for the Seplos multi-pack RS485 bus (`GPIO27` TX, `GPIO26` RX; in the modified wiring connected to pins `1/8`, `2/7`, `3/6` of the Seplos packs’ CAN RJ45 ports).

For this project, the board is used slightly differently:

- RS485 channel #1 = Deye Modbus (`GPIO17` TX, `GPIO16` RX)
- RS485 channel #2 = Seplos multi-pack RS485 bus (`GPIO27` TX, `GPIO26` RX)

Always verify the pin mapping of your specific board revision. If your hardware uses other pins, change `tx_pin` / `rx_pin` in `packages/deye_device.yaml`.

### Alternative hardware

If you do not want to use the bagges board, you can use a single ESP32 board with **two RS485 interfaces**, for example:

- **Waveshare ESP32-S3-RS485-2CH**
  https://www.waveshare.com/esp32-s3-rs485-2ch.htm

> **Important:** The Waveshare ESP32-S3-RS485-2CH has **two RS485/Modbus channels and no CAN
> bus interface**. It replaces only the two RS485 channels (Deye Modbus + Seplos multi-pack
> RS485). If you use CAN between Deye and the Seplos master, that CAN link must remain a
> separate direct cable/connection between Deye BMS CAN and the Seplos master CAN port — the
> Waveshare does not read or pass CAN.

In that case you have to:

1. Adapt the ESP32 board/framework in `base/esp32dev_idf.yaml` (the repo defaults to classic `esp32dev`; the Waveshare board is ESP32-S3 with ESP-IDF).
2. Assign the two Waveshare RS485 channels to the two UARTs in `packages/deye_device.yaml` (`uartdeye` and `uartseplos`). Check the Waveshare wiki for the exact TX/RX/DE pins of your revision.
3. Modify the Seplos cables as **Y-connectors/splitters** so the RS485 pins (`1/8`, `2/7`, `3/6`) of the CAN RJ45 ports are routed to the Seplos RS485 channel. The CAN pair (`4/5`) must be kept separate (direct Deye↔Seplos master CAN if used); the Waveshare has no CAN port.
4. Check the RS485 termination and common ground. The Waveshare channel should be terminated at the bus end if the ESP32 is one end of the RS485 bus.

### Termination reminder

- **RS485/Modbus:** 120 Ω only at the two physical ends of the bus (never in the middle). If the ESP32 is an end node, enable termination on that channel/board; the other end (Deye or the last Seplos pack) must also be terminated if applicable.
- **CAN:** exactly two 120 Ω resistors, one at each bus end.

---

## Which firmware is most suitable firmware for Seplos 10E working with Deye LV hybrid inverter?

This is a summary of the community findings around Seplos EMU1101 (10E/V16) firmware,
multi-pack operation and Deye LV hybrid inverters. It is based on the reverse-engineering
and firmware analysis by privatecoder and on field reports from Deye + Seplos users.

**Useful references**

- Seplos BMS + NEEY commissioning guide (German, original PDF from Google Drive):
  https://drive.google.com/file/d/1R3GPPrd4Uo8ahZtXmFiSyRPbvaTbPG5V/view?usp=sharing
  — local copy in this repository:
  [add. infos/Seplos BMS GuideV2.pdf](<add. infos/Seplos BMS GuideV2.pdf>)
  — referenced for the intended intermittent-charging and commissioning settings. (The later
  `..._240928_124454-1.pdf` Google Drive re-export has identical text; this repo keeps the
  original Word-generated PDF with its original metadata.)
- privatecoder issue comment (soft vs. hard stop summary):
  https://github.com/privatecoder/seplos-mqtt-remote-rs485/issues/18#issuecomment-6082004509
- privatecoder EMU1101 documentation/analysis repository:
  https://github.com/privatecoder/seplos-emu1101-docs
  - Soft stop vs. hard stop:
    https://github.com/privatecoder/seplos-emu1101-docs/blob/main/analysis/firmware/intermittent-recharge-soft-vs-hard-stop.md
  - Firmware changelog:
    https://github.com/privatecoder/seplos-emu1101-docs/blob/main/analysis/firmware/firmware-changelog.md
  - Original images, hashes and versions:
    https://github.com/privatecoder/seplos-emu1101-docs/blob/main/analysis/firmware/original-images.md
  - CAN limits / CCL and DCL:
    https://github.com/privatecoder/seplos-emu1101-docs/blob/main/analysis/protocols/can.md
  - EMU1101-EXT Full (configurable hard stop / CCL ramp):
    https://github.com/privatecoder/seplos-emu1101-docs/blob/main/mod/docs/firmware/ext-full.md
    and
    https://github.com/privatecoder/seplos-emu1101-docs/blob/main/mod/docs/firmware/configurable-ccl-ramp.md
- Akkudoktor forum thread with field reports for 16.06.13 on Deye systems:
  https://akkudoktor.net/t/seplos-bms-v2-10e-neue-firmware-v16-06-13/36430

### Short answer

There is no single firmware that is perfect for every Deye + Seplos installation, because
16.06.13 and 16.06.05_SP80 deliberately behave differently during *Intermittent recharge
waiting*:

- **16.06.05 `_SP80`** is the **vendor special build for “MOS off + intermittent charging”**
  (hard stop). If you specifically need the vendor-described behavior where a full pack
  opens its charge MOSFET while waiting, and you have seen problems with 16.06.13 on your
  Deye LV hybrid (battery not discharging while intermittent charging is active), **16.06.05_SP80**
  is the stock firmware that matches this intended behavior.
- **16.06.13** is the **latest OEM main line** with all later bug fixes and uses **soft stop**
  (charge MOSFET stays closed; only the bank CCL is reduced). Prefer **16.06.13** if you want
  the newest fixes and if soft-stop intermittent charging works in your Deye setup.
- **Do not mix firmware versions across packs.** Master and all slaves should run the same
  version and the same parameter set.
- **Hard stop has real trade-offs** (described below). It is not automatically “safer” for
  every installation. Verify per-pack currents and your load pattern before choosing it.

### What is CCL?

**CCL = Charge Current Limit** (Lade-Stromgrenze). The Seplos master BMS reports CCL to the
Deye inverter to tell it how much charging current the **whole battery bank** may draw.

- Normal case: `CCL = per-pack charge limit × number of chargeable packs`.
- A pack in **Intermittent recharge waiting** counts as **not chargeable**.
- If **all** packs are charge-blocked or waiting, the master sends **`CCL = 0`**.
- Special cases:
  - all chargeable packs have a charge warning → `CCL = 10 A` total
  - highest cell > cell OVP (P4) + 30 mV → `CCL = 0` immediately
  - cell heating enabled and cells cold → heating minimum can raise CCL
    (5 A/pack in 16.06.11, 10 A/pack from 16.06.12)
  - ordinary changes ramp by up to 1 A per online pack per aggregate update
- **DCL** is the opposite direction: **Discharge Current Limit**. A waiting pack still counts
  as discharge-capable for DCL.
- CCL is a *requested limit*, not a physical disconnect; the inverter must obey it. The
  individual cell/pack protection and the current limiter remain separate mechanisms.
- On **Deye protocol 1 (Pylontech-compatible CAN)**: CCL/DCL are sent in CAN frame `0x351`
  (bytes 2–3 and 4–5, 0.1 A units). Charge/discharge-enable bits are in `0x35C` byte 0.
- **Important firmware difference for Deye:**
  - In **16.06.05_SP80** (and older 16.06.04), `0x35C` charge-enable is derived from cell
    voltage (`highest cell ≤ OVP + 30 mV`) and can stay **1** while a pack is waiting.
  - From **16.06.11**, charge-enable follows **CCL ≠ 0** and becomes **0** when all packs are
    waiting. This different signal to the Deye, together with soft vs. hard stop, is the most
    likely reason for the reported difference in Deye behavior.

### What “Intermittent recharge waiting” does

This is controlled by **Function switch Group5 bit 1** and parameter **P80 “Interval charge
capacity”** (BMS default **96 %**). The included commissioning guide recommends **90 %**
instead of the default 96 % so the battery reaches 100 % only about once per day; adjust
this value to your battery size (`add. infos/Seplos BMS GuideV2.pdf`,
point 11).

1. When a pack reaches 100 % (SOC reset via OVP or the 30-minute voltage rule), it enters
   **Intermittent recharge waiting** as long as its rounded SOC is above P80.
2. A waiting pack is excluded from the normal chargeable pack count.
3. Waiting ends when rounded SOC falls to **P80 or below**, or the highest cell voltage falls
   to parameter **P3 or below**. Then the pack is chargeable again and CCL rises. In the
   commissioning guide's words: intermittent charging is activated after 100 % SoC and the
   battery is only allowed to charge again below the configured “Interval charge capacity”
   (recommended: 90 %).
4. While waiting in standby above P80, the SOC counter artificially deducts 0.2 A instead of
   0.03 A (about 0.2 Ah/h; at 280 Ah roughly 56 h from 100 % to 96 % if no exception applies).
5. **Soft stop** (OEM 16.04.06, 16.06.03/04, 16.06.11–16.06.13): the charge MOSFET stays
   closed; only CCL to the inverter is reduced.
6. **Hard stop** (16.06.05_SP80): the “waiting” bit is additionally added to the charge-inhibit
   mask, so the pack **requests its charge MOSFET off**. Exception: if the waiting pack itself
   delivers **more than 10 A for 10 s**, it closes its charge MOSFET again (discharge
   recovery); if its own current falls below 10 A, it opens again.

### Commissioning settings from the included Seplos BMS + NEEY guide

The PDF in [`add. infos/Seplos BMS GuideV2.pdf`](<add. infos/Seplos BMS GuideV2.pdf>)
is a German commissioning guide for a 16S LiFePO4 pack with a Seplos BMS and a NEEY active
balancer. It is not a firmware changelog, but it documents the intended operating behavior
that 16.06.05_SP80 / the “MOS off” intermittent-charging setup is expected to implement.
Key values from the guide:

| Parameter / setting | Guide value | Why / behavior |
|---|---|---|
| Total voltage overvoltage protection | **56.8 V** (3.55 V/cell) | Pack-level OVP. The inverter receives the pack OVP parameter (P14) as its charge voltage (CVL). |
| Total voltage undervoltage protection | **43.2 V** (2.7 V/cell) | Pack-level UVP cut-off. |
| Monomer (cell) low-voltage protection | **2.7 V** | LFP cells tolerate down to about 2.5 V; 2.7 V adds reserve. |
| Total low-voltage alarm | **46.4 V** (2.9 V/cell) | Pre-warning for low pack voltage. |
| Monomer low-voltage alarm | **2.8 V** | Pre-warning below about 5 % SOC. |
| Remaining capacity alarm | **5 %** | Allows discharging down to about 5 % SOC. |
| Remaining capacity protection | **4 %** | Must be lower than the alarm; then disconnects. |
| **Interval charge capacity** | **90 %** | Ends intermittent charging; activated after reaching 100 % SOC. The battery may only charge again below this SOC. Choose it so the battery is fully charged about once per day; adapt to your battery size. |
| Equalization opening/closing pressure | **0.1 V / 0.05 V** | Only relevant when using the Seplos balancing; the guide raises these values when an external active balancer (NEEY) is installed. |
| Static equilibrium time | **1 h** | Hold time at charge voltage for balancing; NEEY handles top balancing in the guide’s setup. |
| NEEY StartVol | **0.005 V** | Cell delta at which NEEY active balancing starts. |
| NEEY SleepVol | **3.37 V** | Below this cell voltage NEEY goes to sleep (below/equal the high-voltage recovery, 54 V = 3.375 V/cell). |
| NEEY EqualizationVol | **3.5 V** | Cell voltage at which NEEY balancing starts (56 V pack / 16 = 3.5 V). |
| NEEY BatCap | **280 Ah** (example) | Nominal capacity of the cells; enter your actual value. |

Additional points from the guide:

- **Warning vs. protection:** warnings do not disconnect the battery; they inform the
  inverter (for example, to limit charge current to 10 A). Only protections disconnect via
  the MOSFETs. A warning should trigger before its protection; “recovery” clears the
  warning/protection.
- **SOC reset to 100 %** can happen through three routes: (1) total overvoltage protection,
  (2) cell overvoltage protection, or (3) holding the pack at the total high-voltage alarm
  (56 V, i.e. 3.5 V × 16 cells) for 30 minutes. The guide keeps the inverter charge voltage
  (CVL/P14) at the total OVP and uses the small measured difference between inverter and
  BMS voltage; after 30 minutes SOC goes to 100 % and intermittent charging activates.
  Ensure the actual cell/pack voltages reach the required thresholds — this is the same
  CVL margin discussed in the hard-stop section above.
- Values marked with `*` in the guide are derived but untested; unexplained specialist
  parameters should be left untouched.
- The guide does **not** explicitly name a firmware version; it describes the intended
  intermittent-charging behavior (charge allowed again below the interval-charge threshold)
  that is relevant when commissioning the 16.06.05_SP80 hard-stop setup.

### Firmware 16.06.05 `_SP80` — “MOS off and intermittent charging”

According to the Seplos guide/manual and the privatecoder analysis:

- The vendor package for **16.06.05_SP80** is described as **“MOS off and intermittent
  charging enabled on power on”**. The “enabled on power on” part is not a code change; it is
  presumably a factory configuration. The code change in SP80 is one byte compared to
  16.06.04: the charge-inhibit mask changes from `0x71` to `0x73`, adding Event 6 bit 1
  (`Intermittent recharge waiting`).
- The BatteryMonitor manual describes the intermittent power supply function as: when SOC
  reaches 100 % and the configured interval-charge capacity (default 96 %) is exceeded, the
  charging MOSFET is cut off and the battery cannot be charged until SOC drops below the
  threshold (or the other release conditions are met).
- **Practical behavior in a multi-pack Deye system:** a full/waiting pack switches its charge
  path (MOSFET) off. It can still discharge through the body-diode path, but only once the
  bus voltage is roughly one diode drop below its own voltage. For small evening loads this
  can mean that effectively **only the other pack supplies the load**, while the waiting pack
  stays near 100 %. Since the master still counts the waiting pack for DCL, the active pack
  can carry up to twice its share; near the per-pack current limit this is a risk.
- With a large load, once the waiting pack itself delivers > 10 A for 10 s, it closes its
  charge MOSFET and normal parallel operation resumes.
- **16.06.05 is based on 16.06.04 and lacks all later fixes:**
  - 16.06.11: Charge Enable = CCL ≠ 0, immediate CCL = 0 above cell OVP + 30 mV, heating
    minimum CCL, CAN MUST support, numerous Modbus blocks
  - 16.06.12: temperature-hysteresis bug fix, multi-pack active CCL, heating request fixes,
    Pylontech ADR handling
  - 16.06.13: Modbus current overflow fix, `0x9000` extended from 21 to 26 registers,
    ASCII/binary tunnel, further fixes
- Also note older 16.06.03–16.06.05 behavior differences: UVP sets SOC to 0 % only while
  discharging (from 16.06.11 always), and SOC voltage calibration starts at 3.000 V (from
  16.06.11 at 2.000 V).

### Firmware 16.06.13 — latest OEM main line (soft stop)

- Latest retained OEM image (`CAN1101[V16.06.13_PN01_250607].ehex`, 2025-06-07), reference
  for the privatecoder analysis and the most bug-fixed mainline version.
- Uses **soft stop** (mask `0x71`). A full/waiting pack keeps its charge MOSFET closed; it is
  held at the charging voltage while other packs continue charging. The master reduces CCL;
  when all packs wait, CCL = 0 and Charge Enable = 0.
- **Deye field report:** In the Akkudoktor forum (including the author of this repository),
  users reported that with **16.06.13 on a Deye LV hybrid**, intermittent charging waiting
  could leave the battery **not discharging** as expected (“Er entlädt nicht mehr obwohl
  intermittent charging gegriffen hat”). Other users run 16.06.13 on larger multi-pack banks
  without problems. The reports are anecdotal, but they are the reason this trade-off is
  documented here.
- If you do not observe that problem, 16.06.13 is the best choice for latest fixes. If you
  do observe it, verify the behavior on your packs before deciding; do not assume that the
  newest version is automatically best for Deye.

### EMU1101-EXT custom firmware

privatecoder also documents **EMU1101-EXT** builds based on 16.06.13:

- **EMU1101-EXT Full 1.6.7**: configurable hard stop (Group0 bits 6/7; published image
  defaults to soft stop), persistent CCL decrease step 1–20 A per online pack per aggregate
  update, extended diagnostics, etc.
- **EMU1101-EXT Light 1.5.6**: smaller feature set, static hard-stop build option.
- These are **independent, heavily emulation-tested but not hardware-tested** images; no
  prebuilt images are shipped in the documentation repository, and you must build/exchange
  them yourself. Use only if you understand the risk and want the modern 16.06.13 fixes plus
  optional hard-stop/CCL-ramp control. They are not the default safe choice for a production
  battery.

### Recommendation for a Deye LV hybrid

| Priority / situation | Recommendation |
|---|---|
| You need the vendor **“MOS off + intermittent charging”** behavior and have seen the 16.06.13 + Deye “not discharging” issue | **OEM 16.06.05_SP80 (hard stop)** — the vendor special build for this behavior. Verify per-pack currents and load sharing first; see the safety checklist below. |
| You want the newest OEM fixes and soft-stop intermittent charging works for you | **OEM 16.06.13 (soft stop)** — recommended default mainline. |
| You want latest fixes **and** selectable hard-stop/CCL ramp, and accept experimental custom firmware | **EMU1101-EXT Full 1.6.7** (default soft; enable hard stop only after testing) — advanced users only. |
| Any mixed pack population | Use the **same firmware** and the **same settings** on master and all slaves. Never mix SP80 and 16.06.11/12/13 on one pack bus. |

**Safety checklist for hard-stop/SP80 (to avoid damage):**

1. Keep all cell/pack protections enabled (OVP, UVP, temperature, current, SOC protection).
2. Set the same parameters on every pack; set **CVL clearly above `N × V_full`** and keep the
   OVP active. With Deye, CVL corresponds to P14; if pack OVP is disabled in BitGroup1 bit 5,
   P14 acts only as CVL, so keep the margin so the SOC reset/30-minute rule works reliably.
3. Verify balancing works and monitor cell-voltage delta.
4. In the waiting state, measure the **current of the waiting pack itself**, not just the total
   battery current. For hard stop you want it to deliver > 10 A for 10 s once the evening load
   starts; otherwise the other pack carries the load alone.
5. Watch load peaks near the per-pack current limit: the master still counts the waiting pack
   for DCL, while it may supply almost no current until the recovery threshold is reached.
6. If you see only one pack discharging or overcurrent alarms, switch intermittent recharge
   off and on again to clear the waiting state temporarily or consider soft-stop 16.06.13 /
   a different firmware choice — and contact/report your observations.
7. Keep a backup of your OEM image and parameters; compare SHA-256 against the hashes in
   `privatecoder/seplos-emu1101-docs` before flashing. Flashing modified firmware is at your
   own risk and may void warranty/support.

### Compatibility with this ESPHome bridge

The ESPHome `seplos_bms` component in this repo reads the Seplos **ASCII protocol frames
`0x42` (telemetry) and `0x44` (alarms)** over the multi-pack RS485 bus; it does **not** use
the Modbus `0x9000` block whose register count changed in 16.06.13. Both 16.06.05_SP80 and
16.06.13 work with the telemetry/alarm frame parsing used here. Always verify the address/DIP
switches and 9600-baud multi-pack bus after a firmware update.

---

## 6. Repository layout and software architecture

```text
deye-bridge/
├── deye-bridge.yaml              # Main configuration: substitutions and package list
├── base/
│   ├── esp32dev_idf.yaml         # Shared ESP32/ESP-IDF base: Wi-Fi, API, OTA, Web Server, buttons, system sensors
│   ├── nvs_clear.h               # Helper to clear ESPHome's Wi-Fi override entry in NVS
│   └── www_v3_patched.js         # Locally bundled patched Web Server v3 front-end
├── packages/
│   ├── deye_device.yaml          # Hardware buses, globals, Seplos instances, Modbus controllers
│   ├── sensors.yaml              # Deye Modbus/template sensors + Seplos pack sensors
│   ├── binary_sensors.yaml       # Deye relay statuses + Seplos binary diagnostics
│   ├── text_sensors.yaml         # Deye status texts + Seplos message texts
│   ├── numbers.yaml              # Deye writable numeric settings + Timer start registers
│   ├── selects.yaml              # Deye mode selectors + BatteryMode helper
│   ├── switches.yaml             # Deye switches + Battery Life switch
│   ├── texts.yaml                # Timer start-time text inputs
│   ├── time.yaml                 # SNTP time + nightly Battery Life automation
│   └── scripts.yaml              # Validates and writes Timer start times to Modbus
├── assets/
│   ├── bagges-wiring-multipack-seplos.png
│   ├── privatecoder-wiring-multipack-seplos.png
│   ├── ui-akku1.png
│   ├── ui-akku2.png
│   ├── ui-configuration.png
│   ├── ui-deye.png
│   ├── ui-diagnostics.png
│   └── ui-system.png
├── add. infos/
│   └── Seplos BMS GuideV2.pdf
├── .gitignore
└── secrets.yaml -> ../secrets.yaml (ignored symlink for local development)
```

### Software credits and base projects

- **Deye configuration** is based on the work of **klatremis**:
  https://github.com/klatremis/esphome-for-deye
- **Seplos BMS component/configuration** is based on the work of **syssi**:
  https://github.com/syssi/esphome-seplos-bms
- This repository uses the upstream `syssi/esphome-seplos-bms` repository as external component source (including multi-pack alarm-frame support). The source is configured in `deye-bridge.yaml`:

```yaml
external_components_source: github://syssi/esphome-seplos-bms@main
```

At compile time ESPHome downloads the external component from GitHub, so the build machine needs internet access (or you can vendor the component locally).

### Data flow

```text
Deye SUN-12K ──RS485/Modbus──► ESP32 uartdeye ──► Deye sensors/numbers/selects/switches
Seplos pack 0 ─┐
Seplos pack 1 ─┼─RS485 multi-pack bus─► ESP32 uartseplos ─► Seplos sensors/diagnostics/texts
Seplos pack 2+ ┘
ESP32 ──Wi-Fi──► Home Assistant API (encrypted) + Web Server v3 (port 80)
```

---

## 7. Getting started

### 7.1 Requirements

- ESPHome **2026.12.2 or newer** (the Web Server v3 sorting groups and the Seplos alarm support rely on recent features; the repo was compiled with ESP-IDF 6.1.1).
- Hardware: bagges board (or equivalent board with two RS485 channels).
- Deye inverter configured as Modbus slave address `01`, 9600 baud.
- Seplos packs wired as described above, unique DIP addresses.
- A `secrets.yaml` file with the required keys (see below).

### 7.2 Required secrets

Create a `secrets.yaml` in your ESPHome configuration directory. **Never commit it.** The repository ignores `secrets.yaml` and only contains `!secret` references.

```yaml
# /config/esphome/secrets.yaml — examples only, replace all values!
domain_iot: ".iot.example.lan"        # suffix used for wifi_address / mDNS domain
api_key: "REPLACE_WITH_BASE64_API_KEY"
wifi_autox: "your-primary-ssid"
wifi_autox_pass: "your-primary-password"
wifi_eg: "your-second-ssid"
wifi_eg_pass: "your-second-password"
wifi_rescue: "your-rescue-ssid"
wifi_rescue_pass: "your-rescue-password"
wifi_ap_pass: "fallback-ap-password"
# ota_pass: "..." # optional; currently not used in the base (OTA uses API encryption)
```

For local development, the repo contains a symlink `secrets.yaml -> ../secrets.yaml`; keep this link ignored by Git.

### 7.3 Configuration substitutions

Open `deye-bridge.yaml` and adjust the substitutions at the top if needed:

| Substitution | Default | Purpose |
|---|---|---|
| `friendly_name` | `Deye-Bridge` | Human-readable name shown in HA/Web Server. |
| `area` | `Keller` | Home Assistant area assigned to the device. |
| `serial_nr` | `deye-bridge-001` | Comment field/serial note for the device. |
| `device_name` | `deye-bridge` | Hostname/mDNS name, fallback AP SSID (`deye-bridge-ap`). |
| `device_type` | `Deye` | Prefix for all Deye entity names/IDs. |
| `device_description` | `Esphome component for Deye sun-12k-sg04lp3` | Informational description. |
| `batterypack0` | `Amy-Bat` | Display prefix for Seplos pack 0 (address `0x00`). |
| `batterypack1` | `Eel-Bat` | Display prefix for Seplos pack 1 (address `0x01`). |
| `modbus_update_interval` | `10s` | Polling interval of the primary Deye controller. |
| `modbus_turnaround_time` | `100ms` | Pause between Modbus requests (prevents bus contention and gives the inverter time to answer). |
| `modbus_controller_id` | `sun12k` | Internal ID prefix for Deye controllers. |
| `external_components_source` | `github://syssi/esphome-seplos-bms@main` | Seplos component source. |
| `domain` | `!secret domain_iot` | Domain suffix used for `wifi_address`. |
| `wifi_address` | `${device_name}${domain}` | Address/domain override used by `wifi.use_address`. |

### 7.4 Build and flash

**Using the Home Assistant Device Builder / ESPHome config root**

Place the repository folder at `/config/esphome/deye-bridge/` and create a tiny wrapper at `/config/esphome/deye-bridge.yaml`:

```yaml
packages:
  remote_config: !include deye-bridge/deye-bridge.yaml
```

Then compile/upload this wrapper with ESPHome / Device Builder. The paths inside the repository (`deye-bridge/base/...`) are relative to the ESPHome configuration root, which is why the wrapper and the folder name matter.

**Command line example (in a local ESPHome installation)**

```bash
esphome config deye-bridge.yaml      # validate YAML and resolve packages
esphome compile deye-bridge.yaml     # build firmware
esphome upload deye-bridge.yaml      # flash via USB or OTA
esphome logs deye-bridge.yaml        # watch logs
```

The first build downloads the external Seplos component from GitHub and can take a few minutes.

### 7.5 Adding more packs

The config contains two packs. To add a third Seplos pack:

1. Set its DIP switches to address `0x02` (see Seplos documentation for the binary DIP pattern).
2. Add a new substitution, e.g. `batterypack2: Third-Bat`.
3. Add a new `seplos_bms` instance in `packages/deye_device.yaml` with `id: batterypack2`, `address: 0x02`, `protocol_version: 0x20`, `seplos_modbus_id: modbus0`.
4. Copy the `batterypack1`/`batterypack0` blocks in `sensors.yaml`, `binary_sensors.yaml` and `text_sensors.yaml` and replace the pack prefix/id with `batterypack2`.
5. Choose the Web Server group for its regular sensors (e.g. add a new group `Akku 3` or reuse one) and keep diagnostics in `grp_diagnostics`.

---

## 8. Configuration reference

### 8.1 `deye-bridge.yaml`

The main file only contains substitutions and the package list. It includes:

- `base`: platform/network/Web Server layer
- `device`: buses, globals, Seplos instances
- per-domain packages: binary sensors, numbers, scripts, selects, sensors, switches, text sensors, texts, time

All packages are merged by ESPHome into one device configuration.

### 8.2 `packages/deye_device.yaml`

#### Globals

| Global | Type | Initial | Restored | Purpose |
|---|---|---|---|---|
| `helper_discharge_current` | int | `100` | yes | Remembers the last valid maximum battery discharge current (> 5 A), so `BatteryMode = Normal` can restore it after using `Hold`. |
| `max_soc` | float | `0.0` | yes | Highest battery state of charge seen today while `Battery Life enabled` is on. Used by the nightly battery-life automation. |
| `target_soc` | float | `30.0` | yes | Current target SoC (%) for the battery-life automation, clamped between 30 % and 85 %. |

#### UART buses

| UART ID | TX pin | RX pin | Baud | Used for |
|---|---|---|---|---|
| `uartseplos` | GPIO27 | GPIO26 | 9600 | RS485 multi-pack bus to the Seplos BMS packs (`rx_buffer_size: 384`). |
| `uartdeye` | GPIO17 | GPIO16 | 9600 | RS485 Modbus bus to the Deye inverter. |

Both UARTs run 8N1 (ESPHome UART defaults: 8 data bits, no parity, 1 stop bit). The config does **not** use an explicit DE/RE direction pin — the hardware/transceivers must handle direction automatically; if your adapter needs a direction pin, add `flow_control_pin` accordingly.

#### Modbus

```yaml
modbus:
  id: modbus1
  uart_id: uartdeye
  turnaround_time: ${modbus_turnaround_time}   # default 100 ms
```

`turnaround_time` is the quiet time between two Modbus requests. It replaces the old `command_throttle` option (which is deprecated/ineffective in ESPHome 2026.12). 100 ms works well for the Deye on a short, clean RS485 bus.

| Controller ID | Address | Poll interval | Purpose |
|---|---|---|---|
| `sun12k` (`${modbus_controller_id}`) | `0x01` | 10 s | All normal Deye entities. |
| `sun12k_slow` (`${modbus_controller_id}_slow`) | `0x01` | 50 s | Only the two large cumulative counters `Total charge of the battery` and `Total discharge of the battery` (previously `skip_updates: 5`, which is deprecated in current ESPHome). |

Both controllers use `setup_priority: -10` and the same Modbus hub; ESPHome serializes the requests.

#### Seplos BMS and multi-pack bus

```yaml
seplos_bms:
  - id: batterypack0
    address: 0x00
    protocol_version: 0x20
    seplos_modbus_id: modbus0
    update_interval: 10s
  - id: batterypack1
    address: 0x01
    protocol_version: 0x20
    seplos_modbus_id: modbus0
    update_interval: 10s

seplos_modbus:
  id: modbus0
  uart_id: uartseplos
  rx_timeout: 150ms
```

- `address`: Seplos pack address (master `0x00`, slave 1 `0x01`).
- `protocol_version: 0x20`: Seplos V2 / V16 (10E) protocol.
- `update_interval: 10s`: how often each pack is polled.
- `rx_timeout: 150ms`: time the Seplos transport waits for/assembles a frame.
- The Seplos component alternates between telemetry (`0x42`) and alarm (`0x44`) requests and decodes both frames. Each pack has its own online tracker; after repeated timeouts the pack is marked offline (`online_status = off`, binary sensors become `unknown`, text sensors show `Offline`).

### 8.3 `base/esp32dev_idf.yaml` — complete setting reference

| Section / key | Value | What it does |
|---|---|---|
| `esphome.name` | `${device_name}` | Node name (`deye-bridge`), used for mDNS/hostname and default AP SSID. |
| `esphome.friendly_name` | `${friendly_name}` | Display name in Home Assistant/Web Server. |
| `esphome.area` | `${area}` | Home Assistant area. |
| `esphome.comment` | `SN ${serial_nr}` | Free-text device comment. |
| `esphome.includes` | `deye-bridge/base/nvs_clear.h` | Adds the NVS helper function to the generated firmware. |
| `esphome.on_boot` (priority 240) | conditional | Runs after Wi-Fi setup (250) and before safe mode (200). If `g_portal_boot` is set, disables Wi-Fi, clears the stored Wi-Fi override, clears STA, re-enables Wi-Fi and starts the 10-minute portal timeout. |
| `esp32.board` | `esp32dev` | Generic classic ESP32 board. Change for ESP32-S3 or other hardware. |
| `esp32.framework` | `esp-idf`, `recommended` | ESP-IDF framework (uses ESP-IDF 6.1.1 with current ESPHome). |
| `safe_mode` | enabled | If the device fails to boot repeatedly, it enters safe mode: serial logs + Wi-Fi + ESPHome OTA only, no web server; auto-reboots after 5 minutes. |
| `globals.g_portal_boot` | bool, restored | Flag telling the next boot to enter the captive portal/AP recovery mode. |
| `globals.g_factory_reset_armed` | bool, not restored | Two-step confirmation flag for the dynamic config reset. |
| `preferences.flash_write_interval` | `15min` | Reduces flash wear by batching state saves to flash every 15 minutes. Restored values can therefore lag behind recent changes unless explicitly saved. |
| `debug` | component | Enables debug sensors (heap, reset reason). |
| `logger.level` | `DEBUG` | Verbose logs for development; set to `INFO` for normal operation if you want fewer logs. |
| `api.encryption.key` | `!secret api_key` | Encrypts the Home Assistant native API (Noise protocol). |
| `api.reboot_timeout` | `0s` | Do not reboot just because the API client disconnects. |
| `ota` / `platform: esphome` | encrypted | Standard ESPHome OTA (port 3232) using API encryption; `on_error` restarts the device. |
| `ota` / `platform: web_server` | enabled at firmware level | The Web Server OTA endpoint handler exists, but `web_server.ota: false` below disables it on the normal listener and only leaves captive-portal recovery. `on_error` restarts. |
| `wifi.power_save_mode` | `none` | Keeps Wi-Fi latency low (important for responsive Web UI/API). |
| `wifi.reboot_timeout` | `0s` | Do not reboot when Wi-Fi is temporarily lost. |
| `wifi.domain` | `${domain}` | Domain suffix for the network. |
| `wifi.use_address` | `${wifi_address}` | Hostname/address override used by ESPHome. |
| `wifi.networks` | 3 networks | Tries `wifi_autox`, `wifi_eg`, then `wifi_rescue` (use a mobile hotspot with the rescue SSID if needed). |
| `wifi.ap` | `${device_name}-ap` | Fallback access point when no configured Wi-Fi is reachable. `ap_timeout: 5min` starts it after 5 minutes without connection. Password from `wifi_ap_pass`. |
| `captive_portal` | enabled | Serves the captive portal on the fallback AP for Wi-Fi setup/recovery. |
| `time` | `homeassistant` | `ha_time`: time synced from Home Assistant for general use. (The nightly Battery Life automation uses the separate SNTP time from `packages/time.yaml`.) |
| `web_server.port` | `80` | Web Server v3 port. |
| `web_server.version` | `3` | Modern Web Server v3 UI. |
| `web_server.local` | `false` | Accessible via the network (not only localhost). |
| `web_server.ota` | `false` | Disables the plaintext Web Server OTA on normal listeners; encrypted ESPHome OTA remains available. |
| `web_server.js_url` | `""` | Do not load JavaScript from a CDN. |
| `web_server.js_include` | `deye-bridge/base/www_v3_patched.js` | Local, patched Web Server v3 front-end bundled with this repo. |
| `web_server.sorting_groups` | see section 13 | Defines `Akku 1`, `Akku 2`, `Deye`, `Diagnostics` and `System`. |
| `script_factory_reset_arm` | 10 s timer | Disarms the factory reset flag after 10 seconds. |
| `script_portal_timeout` | 10 min timer | Reboots via safe reboot if Wi-Fi is still not connected after 10 minutes in portal mode. |
| `button` restart / safe / portal / factory | see section 12 | Manual system controls and recovery tools. |
| `sensor` / `text_sensor` | debug/uptime/Wi-Fi info/version | System health entities shown in the **System** group. |

### 8.4 `packages/time.yaml`

- Defines a second time source `sntp_time` using `pool.ntp.org` with timezone `Europe/Berlin`.
- Every day at **23:00** (`seconds: 0`, `minutes: 0`, `hours: 23`, `days_of_week: MON-SUN`) it runs the Battery Life automation if `Battery Life enabled` is on (see below).
- Keeping a separate SNTP clock means the nightly adjustment also works when Home Assistant time is not synced; the trade-off is that it needs internet access to an NTP server.

### 8.5 `packages/scripts.yaml`

`update_time_register` script (parameters: `time_str`, `point_index`):

- Parses a string like `06:30` using `sscanf("%d:%d")`.
- Converts it to the Deye time-of-use format `HHMM` (`6*100+30 = 630`).
- Writes it to the selected internal Modbus number `Deye_Time_point_1..6` via `number.make_call().set_value(val).perform()`.
- Logs an error if the format is invalid.

---

## 9. Additional ESP32 bridge features (“tweaks”)

These are the conveniences added on top of the plain Deye/Seplos configuration.

### 9.1 Captive Portal button + NVS Wi-Fi override cleanup

- Button **“Captive Portal (AP) starten”** (`btn_portal_boot`, disabled by default in HA/Web UI; enable it in the Web Server “show disabled” view or via HA).
- Pressing it:
  1. sets `g_portal_boot = true` (restored in flash),
  2. waits 1 s,
  3. restarts the ESP32.
- On boot (`on_boot`, priority 240):
  - Wi-Fi is disabled,
  - `dualr3_clear_wifi_override()` in `base/nvs_clear.h` erases ESPHome’s stored Wi-Fi settings/override for the current config version from NVS (legacy function name from the Dualr3 base — the name is historical),
  - STA mode is cleared and Wi-Fi is enabled again,
  - the fallback AP `${device_name}-ap` and captive portal start,
  - `script_portal_timeout` starts a 10-minute timer; if Wi-Fi is still not connected, the device performs `esphome::App.safe_reboot()`.
- This is useful when the device is moved to a different Wi-Fi or when stored settings prevent connecting to the configured networks.

### 9.2 Safe mode

- `safe_mode` is enabled in the base.
- Button **“Safe Mode starten”** (disabled by default) can boot into safe mode manually.
- In safe mode only serial logs, Wi-Fi and ESPHome OTA (port 3232) are available; no web server. The device reboots automatically after 5 minutes.
- Flash from ESPHome OTA/CLI, e.g. `esphome upload --device <ip> deye-bridge.yaml`.

### 9.3 Two-step factory reset (“Dynamische Config löschen”)

- Button **“Dynamische Config löschen”** (`btn_factory_reset_confirm`, disabled by default).
- First press: arms the reset (`g_factory_reset_armed = true`) and starts a 10-second timer (`script_factory_reset_arm`).
- Second press within 10 s: stops the timer, disarms, and presses the internal `factory_reset` button (`btn_factory_reset_apply`), which erases the NVS/configuration and reboots.
- If the second press does not occur within 10 s, the timer disarms automatically. This prevents accidental resets.

### 9.4 Encrypted API and OTA

- `api.encryption.key` encrypts the Home Assistant API connection.
- ESPHome OTA uses the same encrypted framework key (port 3232).
- `web_server.ota: false` removes the plaintext Web Server OTA upload from the normal listener; the captive portal keeps a recovery path only on the fallback AP.
- Both OTA platforms press `restart_button` on error, so a failed update does not leave the bridge in an unknown state.

### 9.5 Multi-Wi-Fi, rescue network and fallback AP

- Three Wi-Fi profiles are tried in order: primary (`wifi_autox`), secondary (`wifi_eg`), rescue (`wifi_rescue`).
- If none connects, after 5 minutes the device starts its own AP `${device_name}-ap` (password `wifi_ap_pass`) with captive portal.
- `power_save_mode: none` avoids Wi-Fi sleep latency.
- `reboot_timeout: 0s` prevents unnecessary reboots during Wi-Fi drops.

### 9.6 Flash wear protection

- `preferences.flash_write_interval: 15min` batches automatic preference writes to flash.
- Values such as restored globals or states can therefore lag behind by up to 15 minutes; important immediate saves need explicit actions/scripts.

### 9.7 Modbus scheduler and bus protection

- Deye is polled every 10 s by `sun12k`.
- Two slow counters are polled every 50 s by a separate controller `sun12k_slow` attached to the same Modbus hub.
- `modbus.turnaround_time: 100ms` spaces requests and gives the inverter time to respond.
- The Seplos component polls each pack every 10 s over its own 9600-baud RS485 bus; telemetry and alarm frames alternate.
- If the inverter or a pack is not connected, you will see timeout logs (`Stop waiting for response…`); this is expected on an unconnected bus and not a firmware fault.

### 9.8 Seplos alarm support (upstream PR #155)

The Seplos external component requests alarm frames (`0x44`) alternately with telemetry frames (`0x42`) and decodes Seplos protocol Table 13:

- binary diagnostics for warning/protection/system fault and per-topic protections
- text diagnostics for errors/warnings/protections/system faults
- raw bitmask sensors for automation/debugging
- offline detection and tests for 15S/16S frames

The component comes from the upstream project `syssi/esphome-seplos-bms`.

### 9.9 Battery Life automation

A custom convenience feature, not an official Deye or Seplos feature:

- Switch **“Battery Life enabled”** (template switch, restored state, default OFF) enables the automation.
- While the switch is on, the Deye `battery capacity` sensor updates the global `max_soc` whenever a higher SoC is seen (`Today Max SoC`).
- Every day at 23:00 Europe/Berlin (SNTP):

```text
if max_soc >= 95 %: target_soc -= 5
else if max_soc < 85 %: target_soc += 5
otherwise: unchanged
clamp target_soc to [30 %, 85 %]
reset max_soc = 0
write target_soc to Deye Time point 1..6 capacity registers (166–171), 1 s apart
```

- The current target is shown by **“Target SoC”**.
- The automation only changes the Deye “Time point N capacity” values; the Deye Time of Use schedule (`Deye-Time of Use`) and the desired charge windows still have to be configured on the inverter. Use with care and monitor the first days.

### 9.10 BatteryMode helper and discharge-current memory

- `Maximum battery discharge current` (`0x6D`, 5–240 A) has an `on_value` hook that stores any value > 5 A in `helper_discharge_current` (initial 100 A). 5 A is the minimum/Hold value and does not overwrite the memory.
- Select **BatteryMode**:
  - **Normal** → writes `abs(helper_discharge_current)` back to Maximum battery discharge current.
  - **Hold** → writes 5 A (the Deye minimum; effectively blocks discharge).
  - **Charge** → not implemented in the inverter registers; behaves like **Hold** and logs a warning. The comment “stop discharging while E-Car is charging” reflects the intended use case, not a real charge command.

### 9.11 Fixed and checked icons + Web Server groups

- Every entity in this repo has an explicit Material Design icon (`icon: "mdi:..."`), checked against the MDI icon list.
- Every non-configuration entity is assigned to a custom Web Server v3 sorting group; all `entity_category: config` entities remain in the automatic **Configuration** section.

### 9.12 Local patched Web Server front-end

- `base/www_v3_patched.js` is a locally bundled, patched copy of the ESPHome Web Server v3 front-end.
- `web_server.js_url: ""` prevents loading JavaScript from the internet; `web_server.js_include` serves the local file. This keeps the UI usable offline and allows local UI tweaks.
- If you update ESPHome, compare/replace this file with the matching Web Server v3 version of your ESPHome release if the UI shows issues.

---

## 10. Deye entity reference

All entity names below use `${device_type}` = **Deye**. Unless noted, all Modbus entities read `holding` registers and are published every 10 s. `L1/L2/L3` are the three grid phases. Values marked **Configuration** have `entity_category: config` and appear in the Web Server’s automatic **Configuration** group; all other Deye entities are in the **Deye** group. `Warning1–3` and `Error1–3` are in **Diagnostics**.

### 10.1 Deye sensors

| Entity name | Source / register | Unit | Explanation |
|---|---|---|---|
| Today Max SoC | Template, `id(max_soc)` | % | Highest Deye battery capacity value seen today while Battery Life is enabled. |
| Target SoC | Template, `id(target_soc)` | % | Current charge target written to the time-point capacity registers by the Battery Life automation (30–85 %). |
| Deye-PV Total Power | Template (PV1 + PV2 power, 5 s) | W | Sum of both PV strings’ instantaneous power. |
| Deye-Heat sink temperature | Holding 541, `S_WORD`, `(raw-1000)*0.1` | °C | Inverter heat-sink temperature. |
| Deye-load frequency | Holding 655, `U_WORD`, ×0.01 | Hz | AC output/load frequency. |
| Deye-inverter-frequency | Holding 638, `U_WORD`, ×0.01 | Hz | Inverter internal/AC frequency. |
| Deye-PV1 Power | Holding 672, `U_WORD` | W | PV string 1 power. |
| Deye-PV2 Power | Holding 673, `U_WORD` | W | PV string 2 power. |
| Deye-PV1 Voltage | Holding 676, `U_WORD`, ×0.1 | V | PV string 1 voltage. |
| Deye-PV2 Voltage | Holding 678, `U_WORD`, ×0.1 | V | PV string 2 voltage. |
| Deye-PV1 Current | Holding 677, `U_WORD`, ×0.1 | A | PV string 1 current. |
| Deye-PV2 Current | Holding 679, `U_WORD`, ×0.1 | A | PV string 2 current. |
| Deye-Daily Production | Holding 529, `U_WORD`, ×0.1 | kWh | Energy produced by PV today. |
| Deye-Total PV Production | Holding 534, `U_DWORD_R`, ×0.1 | kWh | Cumulative PV production (`total_increasing` in HA). |
| Deye-Total Grid Power | Holding 625, `S_WORD` | W | Signed total grid exchange power (direction follows Deye convention). |
| Deye-Daily Energy Bought | Holding 520, `U_WORD`, ×0.1 | kWh | Grid energy imported today. |
| Deye-Daily Energy Sold | Holding 521, `U_WORD`, ×0.1 | kWh | Grid energy exported today. |
| Deye-Total Energy Bought | Holding 522, `U_WORD`, ×0.1 | kWh | Cumulative grid energy imported. |
| Deye-Total Energy Sold | Holding 524, `U_WORD`, ×0.1 | kWh | Cumulative grid energy exported. |
| Deye-Total Consumption | Holding 527, `U_DWORD_R`, ×0.1 | kWh | Cumulative household consumption. |
| Deye-active power generation of today | Holding 502, `S_WORD`, ×0.1 | kWh | Daily active energy generation (register name from Deye map). |
| Deye-Grid Current L1/L2/L3 | Holding 630/631/632, `S_WORD`, ×0.01 | A | Signed grid current per phase. |
| Deye-Grid Voltage L1/L2/L3 | Holding 598/599/600, `U_WORD`, ×0.1 | V | Grid voltage per phase. |
| Deye-Internal CT L1/L2/L3 Power | Holding 604/605/606, `S_WORD` | W | Power measured by the inverter’s internal CT inputs per phase. |
| Deye-Internal total Power | Holding 607, `S_WORD` | W | Sum/overall power of internal CTs. |
| Deye-External CT L1/L2/L3 Power | Holding 616/617/618, `S_WORD` | W | Power measured by external CTs per phase (if installed). |
| Deye-Out-of-grid–total power | Holding 619, `S_WORD` | W | Deye “off-grid / out-of-grid” total power reading. |
| Deye-Load totalpower | Holding 653, `S_WORD` | W | Total load (backup/EPS) power. |
| Deye-Warning1 | Holding 553, `U_WORD` | raw | Warning bitfield 1 (raw integer; see Deye Modbus register documentation). **Diagnostics group.** |
| Deye-Warning2 | Holding 554, `U_WORD` | raw | Warning bitfield 2. **Diagnostics group.** |
| Deye-Warning3 | Holding 555, `U_WORD` | raw | Warning bitfield 3. **Diagnostics group.** |
| Deye-Error1 | Holding 556, `U_WORD` | raw | Error bitfield 1. **Diagnostics group.** |
| Deye-Error2 | Holding 557, `U_WORD` | raw | Error bitfield 2. **Diagnostics group.** |
| Deye-Error3 | Holding 558, `U_WORD` | raw | Error bitfield 3. **Diagnostics group.** |
| Deye-Failure status of communication board | Holding 548, `U_WORD` | raw | Communication-board failure status. |
| Deye-Minimum insulation impedance | Holding 65, `U_WORD`, ×0.1 | kΩ | Minimum measured insulation resistance to ground. |
| Deye-Today charge of the battery | Holding 514, `U_WORD`, ×0.1 | kWh | Battery energy charged today. |
| Deye-Today discharge of the battery | Holding 515, `U_WORD`, ×0.1 | kWh | Battery energy discharged today. |
| Deye-Total charge of the battery | Holding 516, `U_DWORD_R`, ×0.1 | kWh | Cumulative battery charge energy (slow controller, 50 s). |
| Deye-Total discharge of the battery | Holding 518, `U_DWORD_R`, ×0.1 | kWh | Cumulative battery discharge energy (slow controller, 50 s). |
| Deye-battery temperature | Holding 586, `U_WORD`, `(raw-1000)*0.1` | °C | Battery temperature reported by Deye. |
| Deye-battery voltage | Holding 587, `U_WORD`, ×0.01 | V | Battery DC voltage. |
| Deye-battery capacity | Holding 588, `U_WORD` | % | Battery state of charge; `on_value` updates `max_soc` while Battery Life is enabled. |
| Deye-Battery output power | Holding 590, `S_WORD` | W | Signed battery power (charge/discharge direction follows Deye convention). |
| Deye-Battery output current | Holding 591, `S_WORD`, ×0.01 | A | Signed battery current. |
| Deye-The corrected capacity of the battery | Holding 592, `U_WORD` | Ah | Deye’s corrected/usable battery capacity. |

### 10.2 Deye binary sensors

All use `holding` register 552 or 551 and bitmasks; they are in the **Deye** group.

| Entity name | Register / bit | Explanation |
|---|---|---|
| Deye-AC INV relay | 552, bit 0 (`0x1`) | Status of the inverter AC relay. |
| Deye-AC Load relay Reserved | 552, bit 1 (`0x2`) | Reserved load relay status bit. |
| Deye-AC grid relay | 552, bit 2 (`0x4`) | Grid relay status. |
| Deye-AC Generator relay | 552, bit 3 (`0x8`) | Generator relay status. |
| Deye-Turn off⁄on status | 551, bit 0 (`0x1`) | Inverter on/off status bit. |

### 10.3 Deye text sensors

| Entity name | Register / decoding | Explanation |
|---|---|---|
| Deye-GEN Port Status | Holding 133, hex word: `0` = GEN Input, `1` = SmartLoad Output, `2` = Micro INV Input, else `----` | Current function of the Deye generator port. |
| Deye-Running Status | Holding 500, hex word: `0` standby, `1` selfcheck, `2` normal, `3` alarm, `4` fault, else `----` | Current inverter operating state. |

### 10.4 Deye configuration — Numbers

All numbers have `entity_category: config` and therefore stay in the automatic **Configuration** Web Server group. They use `use_write_multiple: true` (Deye expects multi-register writes for these settings). `S_WORD` values are signed; `U_WORD` values unsigned.

| Entity name | Register | Range / step | Unit | What it does |
|---|---|---|---|---|
| Deye-ZeroExport power | 104 | -50…50, step 1 | W | Signed zero-export/import offset (Deye grid export power setpoint). |
| Deye-Maximum battery charge current (max 240A) | 108 | 5…240, step 5 | A | Maximum battery charging current. |
| Deye-Maximum battery discharge current (max 240A) | 109 | 5…240, step 5 | A | Maximum battery discharging current. `on_value` saves values > 5 A in `helper_discharge_current` (see BatteryMode). |
| Deye-Maximum battery_grid charge current (max 150A) | 128 | 0…150, step 5 | A | Maximum grid-charging current for the battery. |
| Deye-Time point 1…6 start | 148…153 (1→148, 2→149, 3→150, 4→151, 5→152, 6→153) | 0…2359, step 1 | HHMM | Internal (`internal: true`) numeric start time for each time-of-use period. Exposed to the user through the `Timer: Startzeit 1…6` text inputs. `on_value` formats the value as `HH:MM` and publishes it to the matching text entity. |
| Deye-Time point 1…6 power | 154…159 | 0…20000, step 500 | W | Power limit for each time-of-use period. |
| Deye-Time point 1…6 capacity | 166…171 | 0…100, step 2 | % | Target charge capacity/SoC for each time-of-use period. The Battery Life automation writes `target_soc` to all six registers every night. |

### 10.5 Deye configuration — Selects

| Entity name | Register / options | What it does |
|---|---|---|
| Deye GEN Port Modus | Holding 133: `GEN Input` (0), `SmartLoad Output` (1), `Micro INV Input` (2) | Selects the operating mode of the generator port. |
| Deye-Energy priority | Holding 141: `Battery first` (0), `Load first` (1) | Chooses whether battery or loads have priority in energy management. |
| Deye-Limit control mode | Holding 142: `Selling first` (0), `Zero export to load` (1), `Zero export to CT` (2) | Grid export/zero-export control strategy. |
| BatteryMode | Template select: `Normal`, `Hold`, `Charge` | Helper for discharge current: **Normal** restores the remembered maximum discharge current (`abs(helper_discharge_current)`); **Hold** writes 5 A; **Charge** is not implemented and behaves like Hold with a warning log. Includes 200 ms delay before the write and 500 ms delay before logging the resulting value. |

### 10.6 Deye configuration — Switches

All switches are `entity_category: config` and use `use_write_multiple: true` unless noted.

| Entity name | Register / bit | What it does |
|---|---|---|
| Battery Life enabled | Template switch (restore default OFF) | Enables the nightly charge-target automation; does not write to Deye directly. |
| Deye_Solar_sell | Holding 145, bit 1 | Enables exporting PV energy to the grid. |
| Deye-Grid_Charge | Holding 130, bit 1 | Enables grid charging of the battery. |
| Deye-Time of Use | Holding 146, bit 1 | Enables the advanced peak-shaving / valley-filling time-of-use schedule. |
| Deye-Time point 1…6 charge enable | Holding 172…177, bit 1 | Enables grid charging in the corresponding time-of-use period. The YAML comment notes that bit 2 can be used instead for generator charging if desired. |
| Deye-Power Off-On | Holding 80, bit 1 | Remote inverter power on/off control. |

### 10.7 Deye configuration — Timer text inputs

| Entity name | What it does |
|---|---|
| Timer: Startzeit 1…6 | Six optimistic text inputs in `HH:MM` format. On change `on_value` executes the `update_time_register` script, which parses the string, converts it to `HHMM` and writes the corresponding internal `Deye-Time point N start` register (148–153). Invalid input logs a warning. In the other direction, number `on_value` writes the formatted time back into the text field if it differs, keeping the text and register in sync. |

---

## 11. Seplos pack entity reference

### 11.1 Pack configuration

| Property | Value | Meaning |
|---|---|---|
| Instances | `batterypack0` (prefix `Amy-Bat`), `batterypack1` (prefix `Eel-Bat`) | Two packs are predefined. |
| Addresses | `0x00` (master), `0x01` (slave 1) | Must match the DIP switch configuration of the Seplos packs. |
| Protocol | `protocol_version: 0x20` | Seplos V2/V16 (10E). |
| Polling | `update_interval: 10s` | Telemetry telemetry/alarm requests alternate. |
| Bus | `seplos_modbus` on `uartseplos` (GPIO27 TX / GPIO26 RX), 9600 baud, `rx_timeout: 150ms` | Multi-pack RS485 bus. |
| Online detection | Internal to the component | After repeated timeouts a pack is marked offline; text sensors show `Offline`, binary sensors become `unknown`. |

Every sensor/entity in this chapter exists **twice**, once for each pack, using the pack prefix in the entity name:

- `Amy-Bat <name>` → `batterypack0` → Web Server group **Akku 1**
- `Eel-Bat <name>` → `batterypack1` → Web Server group **Akku 2**

Diagnostics are in **Diagnostics** for both packs.

### 11.2 Seplos pack sensors (Akku 1 / Akku 2)

| Entity suffix (prefixed with pack name) | Unit | Explanation |
|---|---|---|
| `<pack> min cell voltage` | V | Lowest cell voltage in the pack. |
| `<pack> max cell voltage` | V | Highest cell voltage in the pack. |
| `<pack> min voltage cell` | cell # | Cell number (index) with the lowest voltage. |
| `<pack> max voltage cell` | cell # | Cell number (index) with the highest voltage. |
| `<pack> delta cell voltage` | V | Difference between max and min cell voltage (good balancing indicator). |
| `<pack> average cell voltage` | V | Arithmetic mean of all cell voltages. |
| `<pack> cell voltage 1…16` | V | Individual voltage of cells 1–16 (16S packs; unused cells may show 0 depending on pack configuration). |
| `<pack> temperature 1…4` | °C | Pack/cell temperature sensors 1–4. |
| `<pack> environment temperature` (`temperature_5`) | °C | Ambient/environment temperature sensor. |
| `<pack> mosfet temperature` (`temperature_6`) | °C | Power MOSFET temperature. |
| `<pack> total voltage` | V | Total pack voltage. |
| `<pack> current` | A | Pack DC current (signed; charging/discharging sign follows the Seplos protocol). |
| `<pack> power` | W | Pack DC power. |
| `<pack> charging power` | W | Charging power. |
| `<pack> discharging power` | W | Discharging power. |
| `<pack> residual capacity` | Ah | Remaining/usable capacity. |
| `<pack> battery capacity` | Ah | Current battery capacity configuration. |
| `<pack> rated capacity` | Ah | Rated capacity from BMS settings. |
| `<pack> state of charge` | % | SoC reported by the BMS. |
| `<pack> charging cycles` | count | Number of charge cycles. |
| `<pack> state of health` | % | SoH reported by the BMS. |
| `<pack> port voltage` | V | Voltage at the pack output/port terminals. |

### 11.3 Seplos binary diagnostics (Diagnostics group)

These are `entity_category: diagnostic` and all assigned to **Diagnostics**.

| Entity suffix | What it means |
|---|---|
| `<pack> online status` | Connectivity/online state of the pack on the RS485 bus. |
| `<pack> charging` | BMS reports charging. |
| `<pack> discharging` | BMS reports discharging. |
| `<pack> warning` | At least one active Seplos **warning** (limit reached, BMS has not yet acted). |
| `<pack> protection` | At least one active **protection** (BMS acted, e.g. opened charge/discharge switch). |
| `<pack> system_fault` | Hardware/storage/clock/calibration fault reported by the BMS. |
| `<pack> voltage protection` | Cell or pack over-/undervoltage protection bit is active. |
| `<pack> temperature_protection` | Charge/discharge/environment/MOSFET temperature protection bit is active. |
| `<pack> current_protection` | Overcurrent/short-circuit/transient protection bit is active. |
| `<pack> soc_protection` | Residual capacity protection bit is active. |
| `<pack> balancing` | Cell balancing is currently active. |

### 11.4 Seplos text diagnostics (Diagnostics group)

Text sensors join active messages from the Seplos alarm frame with `; `.

| Entity suffix | Contents |
|---|---|
| `<pack> errors` | **All** active alarm messages (warning + protection + system fault + state messages such as `Intermittent recharge waiting`, `Cell low temperature heating`, `Automatic charging waiting`). |
| `<pack> warning` | Only warning-category messages (limit reached, BMS has not yet acted). |
| `<pack> protection` | Only protection-category messages (BMS has acted). |
| `<pack> system_fault` | Only BMS hardware/storage/clock/calibration faults. |

> **Note on `Intermittent recharge waiting`:** it is a normal operating state, not a fault. In this repository it stays in the `STATE` category, so it appears in `errors` (like the rest of the active messages) but does **not** trigger the `warning` binary/text sensor.

### 11.5 Seplos raw bitmask diagnostics (Diagnostics group, disabled by default)

These sensors are `disabled_by_default: true` because they are raw diagnostic values. Enable them in Home Assistant if you need bit-level automation/debugging.

| Entity suffix | Meaning | Written to text sensors |
|---|---|---|
| `<pack> alarm event 1 bitmask` | Hardware faults (voltage/temperature/current sensor, key switch, cell voltage difference, charge/discharge/current-limit switch faults). | `<pack> errors`, `<pack> system fault text` |
| `<pack> alarm event 2 bitmask` | Cell and pack voltage alarms/protections. | `<pack> errors`, `<pack> warning text` (alarm bits), `<pack> protection text` (protection bits) |
| `<pack> alarm event 3 bitmask` | Cell/pack charge and discharge temperature alarms/protections. | `<pack> errors`, `<pack> warning text` (alarm bits), `<pack> protection text` (protection bits) |
| `<pack> alarm event 4 bitmask` | Environment/MOSFET temperature alarms/protections, cell low-temperature heating, secondary trip protection. | `<pack> errors`, `<pack> warning text` (alarm bits), `<pack> protection text` (protection bits); heating bit only `<pack> errors` |
| `<pack> alarm event 5 bitmask` | Charge/discharge overcurrent alarms/protections, transient overcurrent, output short circuit, lockouts. | `<pack> errors`, `<pack> warning text` (alarm bits), `<pack> protection text` (protection bits) |
| `<pack> alarm event 6 bitmask` | Charge high-voltage protection, intermittent recharge waiting, residual capacity alarm/protection, cell low-voltage charge prohibition, reverse polarity, output connection fault. | `<pack> errors`, `<pack> warning text` (residual capacity alarm), `<pack> protection text` (protection bits), `<pack> system fault text` (output connection fault); recharge waiting only `<pack> errors` |
| `<pack> alarm event 7 bitmask` | Automatic/manual charging waiting states. | `<pack> errors` only |
| `<pack> alarm event 8 bitmask` | EEPROM storage, RTC, voltage/current/zero calibration, calendar synchronization faults. | `<pack> errors`, `<pack> system fault text` |
| `<pack> balancing bitmask` | Per-cell balancing state bits. | — |
| `<pack> disconnection bitmask` | Disconnection status bits reported in the alarm frame. | — |
| `<pack> system status bitmask` | System status bits reported in the alarm frame. | — |

The decoded binary/text entities above are usually much easier to use than these raw masks. The component still documents the full bit meanings in `syssi/esphome-seplos-bms` (`components/seplos_bms/seplos_bms.cpp`, Table 13).

---

## 12. System and device entities

These are provided by `base/esp32dev_idf.yaml` and are in the **System** group (except where noted). The four buttons are `disabled_by_default` unless noted; enable them in the Web Server with “show disabled”/HA if you need them.

| Entity | Type | Default state | What it does |
|---|---|---|---|
| Free Heap | Sensor (kB) | enabled | Free heap memory reported by the debug component. |
| Uptime (Sekunden) | Sensor (s) | enabled | Raw uptime in seconds, updated every 30 s. |
| WiFi Signal Deye-Bridge (`wifi_signal`) | Sensor (dBm) | enabled | Wi-Fi RSSI of the current connection, updated every 10 min. |
| Uptime | Text sensor | enabled | Formatted uptime (`d h m s`), updated every 30 s. |
| IP Addresse | Text sensor | enabled | Current IP address. |
| SSID | Text sensor | enabled | Connected Wi-Fi SSID. |
| MAC | Text sensor | enabled | Wi-Fi MAC address. |
| Reboot-Grund | Text sensor | enabled | ESP32 reset reason (normal, watchdog, etc.). |
| ESPHome Version | Text sensor | enabled | Running ESPHome version. |
| Neustart | Button | enabled | Restarts the ESP32. |
| Safe Mode starten | Button | **disabled by default** | Reboots into safe mode. |
| Captive Portal (AP) starten | Button | **disabled by default** | Sets `g_portal_boot`, restarts, clears Wi-Fi override and starts fallback AP/captive portal with a 10-minute timeout. |
| Dynamische Config löschen | Button | **disabled by default** | Two-step factory reset: press once to arm, press again within 10 s to erase configuration and reboot. |

---

## 13. Web Server v3, groups and icons

The Web Server v3 UI is available at `http://<device-ip>/` (port 80). Its sections are defined in `base/esp32dev_idf.yaml`:

```yaml
web_server:
  port: 80
  version: 3
  local: false
  ota: false
  js_url: ""
  js_include: deye-bridge/base/www_v3_patched.js
  sorting_groups:
    - id: grp_akku1
      name: "Akku 1"
      sorting_weight: 10
    - id: grp_akku2
      name: "Akku 2"
      sorting_weight: 20
    - id: grp_deye
      name: "Deye"
      sorting_weight: 30
    - id: grp_diagnostics
      name: "Diagnostics"
      sorting_weight: 40
    - id: grp_system
      name: "System"
      sorting_weight: 50
```

### Group assignment rules

| Group | Contents |
|---|---|
| **Akku 1** | All non-diagnostic sensors of pack 0 (`Amy-Bat`). |
| **Akku 2** | All non-diagnostic sensors of pack 1 (`Eel-Bat`). |
| **Deye** | All Deye sensors, binary sensors, text sensors and non-configuration status entities. |
| **Diagnostics** | All Seplos binary/text/bitmask diagnostics for both packs plus Deye `Warning1–3` and `Error1–3`. |
| **System** | Base ESP32 entities (Wi-Fi, uptime, memory, system buttons, version). |
| **Configuration** (automatic) | Every entity with `entity_category: config`: Deye numbers, selects, switches and Timer text inputs. These are intentionally **not** assigned to a custom device group, so they remain in the standard Configuration section exactly as ESPHome/Web Server v3 presents them. |

Entities are assigned with:

```yaml
web_server:
  sorting_group_id: grp_diagnostics
```

and icons with:

```yaml
icon: "mdi:alert-outline"
```

If you add a new entity, add an icon and (unless it is a configuration entity) a `sorting_group_id`. ESPHome’s Web Server v3 also has the fallback categories `Sensor and Control`, `Configuration` and `Diagnostic` for entities without a custom group.

The local patched front-end (`www_v3_patched.js`) and the `js_url: ""` setting avoid depending on external CDNs; see section 9.12.

---

## 14. Troubleshooting

### Deye says “Stop waiting for response from 1” / Modbus device offline

- Is the Deye connected to the correct RS485 channel (`uartdeye`, GPIO17 TX / GPIO16 RX)?
- Deye settings: **Advanced Function → Slave**, **Modbus SN 01**, baud **9600**. The config uses address `0x01`.
- Check RS485 A/B polarity, ground reference and 120 Ω termination.
- If nothing is connected, the timeout/offline logs are expected — the controller retries automatically.
- Only one Modbus master/client may talk to the Deye RS485 port at a time (do not run another Modbus client in parallel).

### A Seplos pack is missing or offline

- Check the pack’s DIP switch address matches the YAML (`0x00` master, `0x01` slave 1).
- Check the multi-pack RS485 wiring: pins `1/8` (B), `2/7` (A), `3/6` (GND) of the pack’s **CAN RJ45**, not the normal RS485 port.
- For multi-pack operation the bus must be 9600 baud and properly terminated at both ends.
- Make sure only one pack is master (`0x00`).
- If you use the original bagges RJ45 mapping, remember the PCB’s third port was intended for one pack’s RS485 port; for multiple packs the wiring must be modified as shown in the diagram/privatecoder README.
- For a third pack add a new `seplos_bms` instance and matching entities (section 7.5).

### Values are 10× / 100× too large or wrong

- Check the `filters` section (`multiply: 0.1`, `0.01`, `offset: -1000`) — they convert raw register values. Do not remove them unless your inverter firmware uses different scaling.
- Deye registers and their scaling can depend on firmware/model; verify against the Deye Modbus register map for your inverter.

### Web Server page looks broken or icons are missing

- All built-in entities have explicit MDI icons; check your browser connection to the ESP32.
- The Web Server uses the bundled patched front-end. If you update ESPHome and see UI incompatibilities, replace `base/www_v3_patched.js` with the front-end matching your ESPHome version (or temporarily set `js_url` to the default CDN value).
- If you added your own entity, add `icon:` and `web_server.sorting_group_id` as described in section 13.

### Wi-Fi problems / device not reachable

- The device tries `wifi_autox`, then `wifi_eg`, then `wifi_rescue`; after 5 minutes without connection it starts AP `deye-bridge-ap` (password from `wifi_ap_pass`) with captive portal.
- Enable the disabled button **“Captive Portal (AP) starten”** in the Web Server/Home Assistant, press it once: the device clears the stored Wi-Fi override in NVS and restarts into the captive portal. It will reboot automatically after 10 minutes if still not connected.
- For a stuck device use **Safe Mode** (serial/WiFi/ESPHome OTA only, auto-reboot after 5 min) or flash via USB.

### OTA fails

- Web Server OTA (`/update`) is intentionally disabled on the normal listener (`web_server.ota: false`); use encrypted ESPHome OTA (port 3232) or USB.
- In safe mode only ESPHome OTA/serial is available; e.g. `esphome upload --device <ip> deye-bridge.yaml`.

### Restored values seem stale after a reboot

- `preferences.flash_write_interval: 15min` batches flash writes. Changes saved within the last interval may not be persisted until the next write; trigger an explicit save/action if immediate persistence is required.

---

## 15. Credits and disclaimer

### Credits and upstream links

- **Hardware:** bagges — https://github.com/bagges/deye-esp32-bridge
- **Multi-pack Seplos RS485 wiring findings:** privatecoder — https://github.com/privatecoder/seplos-mqtt-remote-rs485
- **Deye ESPHome configuration inspiration:** klatremis — https://github.com/klatremis/esphome-for-deye
- **Seplos BMS ESPHome component:** syssi — https://github.com/syssi/esphome-seplos-bms
- **This repository:** `autox86/deye-bridge` (ESPHome configuration; external component from `syssi/esphome-seplos-bms`)

### Safety and disclaimer

- This repository contains community-built configuration and documentation for demonstration/DIY purposes. There is **no warranty** and no guarantee of correctness, completeness or suitability for a particular battery/inverter installation.
- Battery systems and inverters involve dangerous DC and AC voltages and high currents. Wiring, fusing, grounding, insulation and termination must be performed by qualified personnel according to local regulations and the manufacturer’s instructions.
- Modbus write controls (charge/discharge currents, time-of-use schedules, Battery Life, BatteryMode, factory reset) can change the behaviour of your battery/inverter system. Verify every setting and test carefully before relying on it.
- Never commit your `secrets.yaml`, API keys, Wi-Fi passwords or other credentials to this public repository.
- Respect the licenses of the upstream projects and hardware designs.
