# UniMeasure – veggskjerm og nivåmåler for gjæringskar

To deler som snakker sammen over Bluetooth:

- **Veggskjermen** henger på veggen ved ett gjæringskar og får strøm fra USB-C. Forsiden viser temperatur og SG fra karets RAPT Pill, med graf for siste uke (kan endres under *Innstillinger → Skjerm*: 1 døgn, 3 døgn, 1 uke, 2 uker eller hele ølet). Grafen lagres hver halvtime og overlever omstart. Skjermen regner også om målingene fra målehodet til liter ut fra din egen kalibrering.
- **Målehodet** er en liten batteridrevet boks uten skjerm. Den settes på 4"-flensen på tanken, måler avstanden ned til væsken med ultralyd og sender tallet til veggskjermen.

Én skjerm hører til ett kar. Har du flere kar, får hvert kar sin egen skjerm med egen kalibrering og egen Pill. Det samme målehodet kan brukes på alle karene.

Virker uten Home Assistant og uten sky. Wi-Fi brukes bare til klokke, oppdateringer og (valgfritt) Brewfather.

| Del | Maskinvare |
|---|---|
| Veggskjerm | Sunton ESP32-8048S043C (4,3", 800×480, berøring) |
| Målehode | ESP32 DevKit V1 (ESP-WROOM-32, 30 pinner), HC-SR04P, DS18B20, 18650-batteri med lade-/boostmodul |

## Installere

Åpne nettsiden for prosjektet (GitHub Pages) i Chrome eller Edge. Koble til én del om gangen med USB-C og trykk knappen for den delen.

## RAPT Pill

Sett Pillen til **Bluetooth** i oppsettsiden til Pillen. Den dukker da opp under *Innstillinger → Øl og Pill* på skjermen, og du trykker **Velg** på Pillen som ligger i karet. Skjermen lytter bare; den sender ingenting til Pillen.

Pillen sender bare en kort stund om gangen, med tiden du har valgt mellom hver sending, og sover ellers. Den sover også når den ligger flatt. Skjermen kan ikke vekke den. Etter et strømbrudd viser skjermen derfor siste måling i grått med merket **VENTER** til Pillen sender igjen. Skjermen husker hvilken Pill som er valgt, så du trenger ikke velge den på nytt.

Pillen regner ut SG fra hvor mye den heller. Flyter den ikke fritt i væske, sender den et meningsløst tall. Da viser skjermen merket **HAR KONTAKT**, temperaturen og «Ikke i væske» der SG ellers står, og sier om Pillen står rett opp, ligger flatt eller står på hodet. Tallet Pillen sendte, står under *Innstillinger → Diagnose*.

## Hvis skjermen starter på nytt av seg selv

Skjermen viser da siden **Siste feil** med årsak og adresser. Ta et bilde av den. Rapporten ligger også under *Innstillinger → Diagnose → Vis siste feil* og på skjermens nettside. Symbolfilen som trengs for å tolke adressene, ligger som vedlegg til byggingen på GitHub (*Actions → Bygg fastvare → Artifacts*).

## Nytt øl

Når et nytt øl skal på tanken, trykker du *Innstillinger → Øl og Pill → Nytt øl*. Veiviseren spør hvor ølet kommer fra (Brewfather eller skriv inn selv), OG (kan hoppes over) og mengden på tanken (bare hvis tanken er kalibrert, og kan hoppes over). Når du trykker **Start nytt øl**, starter grafen og dagtelleren på nytt. Forsiden viser da navn, dag, mengde og alkoholprosent.

## Brewfather (valgfritt)

Åpne skjermens IP-adresse i nettleseren (står under *Innstillinger → Diagnose*).

- **Hente batcher til skjermen:** lim inn **Brewfather bruker-ID** og **Brewfather API-nøkkel**. Nøkkelen lager du i Brewfather under *Settings → API*, og den trenger bare rettigheten *Read Batches*. Veiviseren «Nytt øl» viser da batchene som står som *Fermenting*.
- **Sende målinger til Brewfather:** lim inn **Brewfather Custom Stream-ID** fra *Settings → Power-ups → Custom Stream*. Skjermen sender da hvert 16. minutt som `UniMeasure-` pluss fire tegn fra sin egen adresse. Brewfather logger ikke målingene på en batch før du har trykket **Attach** på enheten inne på batchen (*Fermenting → Readings → Devices*). Det kan ikke gjøres utenfra.

## Gi ut en ny versjon

1. Gjør endringene.
2. Øk versjonsnummeret i `VERSION` (f.eks. `0.2.0` → `0.3.0`).
3. Commit og push til `main`.

GitHub Actions bygger begge fastvarene og legger dem ut på GitHub Pages. Veggskjermen finner sin under *Innstillinger → Oppdatering*. Målehodet har ikke Wi-Fi og oppdateres med USB-kabel fra nettsiden.

## Filer

| Fil | Innhold |
|---|---|
| `nivamaler.yaml` | Veggskjermen: maskinvare, Bluetooth-lytting, Wi-Fi, oppdatering og logikk |
| `nivamaler/ui.yaml` | Alle skjermbildene |
| `malehode.yaml` | Målehodet: sensorer, batterimåling og Bluetooth-sending |
| `nivamaler/nivamaler.h` | Felles kode: kalibrering, tolking av Pill og målehode, graf |
| `nivamaler/fonts/` | Space Grotesk (SIL Open Font License) |
| `static/index.html` | Installasjonssiden |
| `.github/workflows/build.yml` | Bygging og publisering |
| `VERSION` | Versjonsnummeret som publiseres |

## Pinner på målehodet (ESP32 DevKit)

| Funksjon | Pinne på kortet |
|---|---|
| HC-SR04P Trig | TX2 (GPIO17) |
| HC-SR04P Echo | RX2 (GPIO16) |
| HC-SR04P VCC / GND | 3V3 / GND (høyre rad) |
| DS18B20 data | D23 |
| DS18B20 + | D22 (pinnen gir 3,3 V) |
| DS18B20 − | D21 (pinnen er GND) |
| Batterimåling (midt mellom to 220 kΩ) | D34 |
| Strøm inn fra boostmodulen (5 V via bryter) | VIN / GND (venstre rad) |

Veggskjermen har ingen ledninger utenom USB-C.

## Slik sender målehodet

Bluetooth-annonsering med produsentnummer `0xFFFF` og 11 byte: `'U' 'M'`, versjon, flagg, avstand i mm, temperatur × 100, batteri i mV og en teller. Fire pakker i sekundet. Skjermen regner selv om til liter og retter for lufttemperatur.
