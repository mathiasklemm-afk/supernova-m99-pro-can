# Supernova M99 Pro · CAN Controller

**ESP32-C3 · Greyp OEM · CAN 500 kbit/s · PlatformIO**

> [!NOTE]
> **Im Labor erprobt und an einem E-Bike mit Bosch-CAN erfolgreich eingebaut.**  
> Die Firmware stellt die CAN-Nachrichten bereit, die der Greyp-OEM-Scheinwerfer zum Betrieb erwartet.

*ESP32-C3 CAN-bus controller for the Supernova M99 Pro Greyp OEM e-bike headlight, with automatic and manual lighting modes.*

> [!TIP]
> **Feedback erwünscht!** Möchtest du die Firmware ausprobieren? Teile bitte schon vor dem Download kurz dein Lampenmodell und Vorhaben mit. Nach dem Test freuen wir uns über deine Erfahrungen – auch über Probleme.
>
> [💬 Feedback geben / Share feedback](https://github.com/mathiasklemm-afk/supernova-m99-pro-can/issues/new?title=Feedback%3A%20Supernova%20M99%20Pro&body=%23%23%23%20Lampe%20%2F%20Headlight%0AModell%2C%20OEM-Version%20%2F%20Model%2C%20OEM%20version%3A%0A%0A%23%23%23%20Aufbau%20%2F%20Setup%0AE-Bike-System%20und%20CAN-Hardware%20%2F%20E-bike%20system%20and%20CAN%20hardware%3A%0A%0A%23%23%23%20Vorhaben%20oder%20Test%20%2F%20Intended%20use%20or%20test%0AWas%20m%C3%B6chtest%20du%20testen%3F%20Was%20hat%20funktioniert%2C%20was%20nicht%3F%20%2F%20What%20do%20you%20want%20to%20test%2C%20what%20worked%20or%20didn't%3F%0A%0A%23%23%23%20Hinweise%20%2F%20Suggestions%0A%0A) · Takes just a minute. Please tell us your lamp model, setup and test results.

[Funktionsweise](#funktionen) · [Hardware](#hardware) · [Schaltplan](#schaltplan) · [Installation](#installation) · [CAN-Protokoll](#can-protokoll) · [Lizenz](#lizenz)

## Funktionen

- **CAN-Heartbeats:** Batterie- und Geschwindigkeitsdaten im 100-ms-Takt halten die Lampe aktiv.
- **Smart-Auto:** Der interne Lichtsensor steuert die Beleuchtung mit 1 s Hysterese, um Flackern bei kurzen Lichtwechseln zu vermeiden.
- **Originaler Fernlichttaster:** Kurzer Klick wechselt die Lichtstufe; 3 s halten wechselt zwischen Automatik und manuellem Modus (3× Lichtsignal als Bestätigung).

| Modus | Lichtsteuerung |
| :--- | :--- |
| ☀️ Tag (Auto) | Standlicht (DRL) ↔ Abblendlicht per Tastendruck. Manuell aktiviertes Abblendlicht bleibt an, bis es zurückgeschaltet wird. |
| 🌙 Nacht (Auto) | Automatisch Abblendlicht; per Taster zwischen Abblend- und Fernlicht wechseln. Beim Hellerwerden geht Fernlicht automatisch zurück auf Abblendlicht. |
| ✋ Manuell | Ohne Lichtautomatik: DRL → Abblendlicht → Fernlicht ↔ Abblendlicht. Doppelklick im Abblendlicht schaltet zurück auf DRL. |

## Hardware

| Bauteil | Ausführung |
| :--- | :--- |
| Mikrocontroller | ESP32-C3 (`esp32-c3-devkitm-1`) |
| CAN-Transceiver | WCMCU-230 / SN65HVD230 · **3,3 V** |
| Scheinwerfer | Supernova M99 Pro **Greyp OEM**, 4-polig: VCC, GND, CAN-H, CAN-L |
| Diagnose (optional) | CANable + TSMaster |

> [!IMPORTANT]
> Die Lampe benötigt eine separate, zur OEM-Ausführung passende Versorgung. Die ESP32-Logik arbeitet mit **3,3 V**; den SN65HVD230 ausschließlich mit 3,3 V versorgen. Alle Komponenten teilen sich die Masse.

## Schaltplan

```mermaid
flowchart LR
    subgraph ESP["ESP32-C3"]
        E21["GPIO21 · TX"]
        E20["GPIO20 · RX"]
        E3V["3V3"]
        EG["GND"]
    end

    subgraph TRANS["WCMCU-230 · SN65HVD230"]
        CTX["CTX"]
        CRX["CRX"]
        VCC["3V3"]
        TG["GND"]
        CH["CAN-H"]
        CL["CAN-L"]
    end

    subgraph M99["Supernova M99 Pro · Greyp OEM"]
        LH["CAN-H"]
        LL["CAN-L"]
        LV["VCC"]
        LG["GND"]
    end

    subgraph POWER["Lampenversorgung"]
        VP["Plus"]
        VM["Minus"]
    end

    subgraph PROBE["CANable · optional für TSMaster"]
        PH["CAN-H"]
        PL["CAN-L"]
        PG["GND"]
    end

    E21 --> CTX
    CRX --> E20
    E3V --- VCC
    EG --- TG
    CH --- LH
    CL --- LL
    TG --- LG
    VP --- LV
    VM --- LG
    CH --- PH
    CL --- PL
    TG --- PG
```

<details>
<summary><strong>Pinbelegung und Messanschluss</strong></summary>

| ESP32-C3 | WCMCU-230 | Funktion |
| :--- | :--- | :--- |
| 3V3 | 3V3 | Versorgung |
| GND | GND | Masse |
| GPIO21 | CTX | CAN TX |
| GPIO20 | CRX | CAN RX |
| – | CANH | CAN-H zur Lampe |
| – | CANL | CAN-L zur Lampe |

GPIO20/21 sind für CAN reserviert; der serielle Monitor nutzt USB-Serial/JTAG. Der optionale CANable wird per USB versorgt und parallel an CAN-H, CAN-L und GND angeschlossen. Sein 5-V-Ausgang bleibt frei. Die Pinbeschriftungen sind maßgeblich; die physische Reihenfolge hängt vom Stecker und der Platine ab.

</details>

## Installation

1. Repository klonen und in VS Code mit [PlatformIO](https://platformio.org/) öffnen.
2. ESP32-C3 anschließen. Zielumgebung: `esp32c3`.
3. Firmware kompilieren und auf den ESP32-C3 laden. Der interne TWAI-Controller wird verwendet; eine externe CAN-Bibliothek ist nicht erforderlich.

Alternativ über das PlatformIO-Terminal:

```bash
pio run
pio run -t upload
pio device monitor
```

## CAN-Protokoll

**Standard CAN (11 Bit) · 500 kbit/s · Reverse Engineering**

| CAN-ID | Richtung | Funktion / Daten |
| :--- | :---: | :--- |
| `0x402` | TX | Batterie-Status · Byte 0 = 100 % |
| `0x201` | TX | Geschwindigkeits-Signal · Byte 0/1 ≈ 30 km/h |
| `0x167` | TX | Lichtbefehl · Byte 0: 0 Aus, 1 DRL, 2 Abblendlicht, 3 Fernlicht |
| `0x170` | RX | Taster: Byte 0, Bit `0x80` · Sensor: Byte 1 (0 dunkel, 255 hell) |

<details>
<summary><strong>Erfahrungen und Fehlerdiagnose aus dem Labor</strong></summary>

Zwei neue CAN-Transceiver führten zu wiederholtem `TWAI Bus-Off` und einer stehenden TSMaster-Anzeige. `0x170` war sichtbar, `0x167` reagierte nicht. Mit einem funktionsfähigen Transceiver lief der Aufbau aus ESP32 und CANable ohne weiteren CAN-Knoten bei 500 kbit/s. Anschließend funktionierte auch der Einbau am Bosch-CAN-E-Bike.

</details>

## Lizenz

Für Quellcode, Firmware und begleitende Projektdokumentation gilt die [Supernova M99 Pro CAN Noncommercial License](LICENSE). Nutzung, Änderungen und Weitergabe sind nur für nichtkommerzielle Zwecke erlaubt. Kommerzielle Nutzung, etwa in Verkaufsprodukten, bei bezahlten Dienstleistungen oder für geschäftliche Zwecke mit kommerziellem Vorteil, erfordert die vorherige schriftliche Zustimmung der jeweiligen Rechteinhaber.
