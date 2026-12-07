# UniMeasure – nivåmåler for gjæringstanker

Bærbar volummåler for Brewtools MiniUni og andre tanker. Den settes på 4"-flensen, måler avstanden ned til væsken med ultralyd og regner om til liter ut fra din egen kalibrering.

- **Skjerm:** Sunton ESP32-8048S043C (4,3", 800×480, berøring)
- **Sensorer:** HC-SR04P (avstand), DS18B20 (lufttemperatur for lydhastighet)
- **Valgfritt:** 18650-batteri med lademodul og batterimåling på IO12
- **Programvare:** ESPHome med LVGL. Virker uten Home Assistant.

## Installere

Åpne nettsiden for prosjektet (GitHub Pages) i Chrome eller Edge, koble til skjermen med USB-C og trykk **Installer**.

## Gi ut en ny versjon

1. Gjør endringene.
2. Øk versjonsnummeret i `VERSION` (f.eks. `0.1.0` → `0.2.0`).
3. Commit og push til `main`.

GitHub Actions bygger fastvaren og legger den ut på GitHub Pages. Målerne finner den under *Innstillinger → Oppdatering*.

## Filer

| Fil | Innhold |
|---|---|
| `nivamaler.yaml` | Maskinvare, sensorer, Wi-Fi, oppdatering og logikk |
| `nivamaler/ui.yaml` | Alle skjermbildene |
| `nivamaler/nivamaler.h` | Kalibrering, interpolasjon og hjelpefunksjoner |
| `nivamaler/fonts/` | Space Grotesk (SIL Open Font License) |
| `static/index.html` | Installasjonssiden |
| `.github/workflows/build.yml` | Bygging og publisering |
| `VERSION` | Versjonsnummeret som publiseres |

## Pinner

| Funksjon | Pinne | Kontakt |
|---|---|---|
| HC-SR04P Trig | GPIO17 | P4-3 |
| HC-SR04P Echo | GPIO18 | P4-4 |
| DS18B20 data | GPIO11 | P2-2 |
| Batterimåling (valgfri) | GPIO12 | P2-3 |
| Strøm til sensorer | 3V3 / GND | P4-2 / P4-1 |
