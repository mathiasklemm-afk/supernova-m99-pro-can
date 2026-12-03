# Supernova M99 Pro (Greyp OEM) - CAN Bus Controller

Ein ESP32-basiertes Firmware-Projekt, um die **Supernova M99 Pro (Greyp OEM Edition)** über den CAN-Bus mit einem ESP32-C3 anzusteuern. Der Aufbau wurde im Labor erprobt und läuft im eingebauten Zustand an einem **E‑Bike mit Bosch-CAN**. Die Lampe bleibt die Greyp-OEM-Ausführung. Der ESP32-C3 liefert die CAN-Nachrichten, die sie vom ursprünglichen Greyp-System erwartet.

Da die Greyp-Version der M99 Pro auf proprietäre CAN-Signale des E-Bikes angewiesen ist und sich ohne diese weigert einzuschalten, emuliert dieses Projekt den Motor-/Batterie-Controller. Es hält die Lampe mit zyklischen Heartbeats am Leben und bietet eine hoch entwickelte Logik für den Fernlicht-Schalter und den internen Lichtsensor.

## Features

*   **Motor Simulator (Heartbeats):** Sendet zyklisch (alle 100ms) die benötigten Batterie- (0x402) und Geschwindigkeitsdaten (0x201), damit die Lampe aktiv bleibt.
*   **Intelligente Taster-Logik:** Erkennt den originalen Supernova-Fernlichtschalter (Flankenerkennung über CAN-ID `0x170`, Bit `0x80`).
    *   **Kurzer Klick:** Schaltet Lichtmodi um (Auto-Override oder manuell).
    *   **Langer Klick (3 Sek.):** Wechselt zwischen **Smart-Auto** und **Rein Manuellem Modus** (bestätigt durch 3x visuelles Flackern der Lampe).
*   **Smarte Software-Automatik (Standard):**
    *   Nutzt den internen Lichtsensor der Lampe mit einer **1-sekündigen Hysterese-Verzögerung**, um nervöses Flackern (z. B. durch Alleen oder Straßenlaternen) zu verhindern.
    *   **Tag-Modus:** Startet im Standlicht (DRL). Taster toggelt zwischen DRL und manuellem Abblendlicht (Modus 2). **Hinweis:** Einmal aktiviert, bleibt das Abblendlicht als Override an, bis es manuell zurückgeschaltet wird.
    *   **Nacht-Modus:** Schaltet automatisch auf Abblendlicht. Taster toggelt zwischen Abblend- und Fernlicht.
    *   **Auto-Sicherheit:** Beim Verlassen von Dunkelheit regelt nur das Fernlicht automatisch auf Abblendlicht zurück. Das Abblendlicht bleibt als Sicherheitsfaktor aktiv.
*   **Manueller Modus:** Deaktiviert alle Sensoren für maximale Kontrolle.
    *   **Zyklus:** Standlicht (1) -> 1x Klick -> Abblendlicht (2) -> 1x Klick -> Fernlicht (3) -> 1x Klick -> Abblendlicht (2)...
    *   **Ausschalten:** Im Abblendlicht (2) führt ein **Double-Click** (2x kurz drücken) zurück in das Standlicht (1).
    *   **Umschalten:** 3s Fernlicht-Taster halten wechselt zurück in den Smart-Auto Modus.

## Hardware-Anforderungen

*   **Mikrocontroller:** ESP32-C3 (PlatformIO-Ziel `esp32-c3-devkitm-1`)
*   **CAN-Transceiver:** WCMCU-230 mit SN65HVD230 (3,3 V)
*   **Lampe:** Supernova M99 Pro in der Greyp OEM Version (4-poliger Anschluss: VCC, GND, CAN-High, CAN-Low)
*   **Spannung:** Die M99 Pro benötigt eine kräftige Spannungsversorgung (oft 12V bis 48V). Achtung: Logikpegel des ESP32 sind 3.3V!

## Verkabelung (Pinout)

| ESP32-C3 Pin | WCMCU-230 Pin | Funktion |
| :--- | :--- | :--- |
| 3V3 | 3V3 | Stromversorgung (nicht mit 5 V versorgen) |
| GND | GND | Masse |
| GPIO21 | CTX | CAN TX vom ESP32-C3 zum Transceiver |
| GPIO20 | CRX | CAN RX vom Transceiver zum ESP32-C3 |
| — | CANH | CAN-High zur Lampe |
| — | CANL | CAN-Low zur Lampe |

Der serielle Monitor verwendet den nativen USB-Serial/JTAG-Anschluss des ESP32-C3. GPIO20 und GPIO21 sind für den CAN-Transceiver reserviert.

### Schaltplan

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

Die Lampe erhält ihre Versorgung am VCC-Anschluss aus der passenden Lampenversorgung. ESP32, Transceiver, Lampe und Messadapter teilen sich die Masse. Der CANable wird über USB versorgt und zum Mithören parallel an CAN-H und CAN-L angeschlossen. Sein 5-V-Ausgang bleibt frei.

Der Plan zeigt die Verbindungen nach Pinbeschriftung. Die physische Reihenfolge der Pins richtet sich nach dem verwendeten Stecker und der Platine.

## Kompilieren & Flashen

Dieses Projekt nutzt [PlatformIO](https://platformio.org/).
1. Klonen des Repositories.
2. In VS Code / PlatformIO öffnen.
3. Der interne TWAI-Controller des ESP32-C3 wird verwendet; eine externe CAN-Bibliothek ist nicht nötig.
4. Auf den ESP32 kompilieren und hochladen.

## Protokoll-Details (Reverse Engineered)

Die Firmware kommuniziert im Standard 11-Bit CAN (500 kBit/s).
*   **TX 0x402:** Batterie-Status (Byte 0 = 100%).
*   **TX 0x201:** Geschwindigkeits-Signal (Byte 0/1 = ~30 km/h).
*   **TX 0x167:** Lampen-Befehl (Byte 0: 0=Aus, 1=Standlicht, 2=Abblend, 3=Fernlicht).
*   **RX 0x170:** Sensor / Taster Status der Lampe.
    *   `Byte 0`: Bit `0x80` signalisiert den Taster-Status.
    *   `Byte 1`: Helligkeitswert des Lichtsensors (0 = dunkel, 255 = hell).

## Fehlerdiagnose aus dem Labor

Zwei neue CAN-Transceiver-Module verursachten im Labor Fehler. Die Anzeige in TSMaster mit CANable blieb stehen. Am ESP32-C3 zeigte das serielle Log wiederholt `TWAI Bus-Off`; auf dem Bus war der Tastendruck auf `0x170` sichtbar, aber `0x167` änderte sich dabei nicht.

Mit einem funktionsfähigen CAN-Transceiver lief der Laboraufbau mit ESP32 und CANable ohne einen weiteren CAN-Knoten. Anschließend funktionierte die Steuerung auch nach dem Einbau in das E‑Bike mit Bosch-CAN. Die aktive Firmware und TSMaster waren für diese Diagnose auf 500 kbit/s eingestellt.

## Lizenz

Für Quellcode, Firmware und begleitende Projektdokumentation gilt die [Supernova M99 Pro CAN Noncommercial License](LICENSE). Nutzung, Änderungen und Weitergabe sind nur für nichtkommerzielle Zwecke erlaubt. Kommerzielle Nutzung, etwa in Verkaufsprodukten, bei bezahlten Dienstleistungen oder für geschäftliche Zwecke mit kommerziellem Vorteil, erfordert die vorherige schriftliche Zustimmung der jeweiligen Rechteinhaber.

Für bereits unter der MIT-Lizenz veröffentlichte Fassungen gelten die damals erteilten Rechte weiter.
