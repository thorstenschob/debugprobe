# FREERTOS_SUBMODULE_SETUP.md — Reproduzieren/Aktualisieren des `freertos`-Submodule-Pins

Arbeitsanleitung: Wie man von einem unveränderten, frisch geklonten
`raspberrypi/debugprobe`-Checkout (`freertos`-Submodule auf Commit `682f051`
fixiert, noch ohne RP2350-Unterstützung) zu dem Stand gelangt, den dieses
Projekt (`link3cdc-on-pico2`) tatsächlich benötigt (`freertos` auf Tag `V11.3.3`
fixiert, einschließlich der verschachtelten Submodule
`Community-Supported-Ports`/`Partner-Supported-Ports`, welche den RP2350 ARM NTZ
FreeRTOS-Port bereitstellen).

## Kurzfassung (TL;DR) — Hierfür sind weder ein GitHub-Push noch ein Fork oder Schreibrechte erforderlich

Ein Git-Submodule-Eintrag ist **lediglich ein Commit-Zeiger („Gitlink“)**, der im
Verzeichnisbaum *unseres eigenen* Repositories gespeichert wird – es handelt
sich nicht um eine Kopie der Submodule-Historie, die wir verändern. Das
Aktualisieren („Bumpen“) des Pins bedeutet:

1. Auschecken eines anderen (bereits existierenden, öffentlichen) Commits
   innerhalb des Submodule-Verzeichnisses.
2. Committen der Tatsache, dass unser Repository nun auf diesen anderen Commit
   verweist – dieser Commit erfolgt in **unserem eigenen Repository `link3cdc-on-pico2`**,
   für das wir bereits volle Schreibrechte besitzen.

Wir müssen zu keinem Zeitpunkt etwas in `FreeRTOS/FreeRTOS-Kernel` (oder dessen
verschachtelte `*-Ports`-Repositories) schreiben, forken oder pushen – wir
*lesen* dort ausschließlich bereits vorhandene Commits. Falls das „Pushen eines
Commits“ blockiert schien, betraf dies mit an Sicherheit grenzender
Wahrscheinlichkeit den Push nach `link3cdc-on-pico2` selbst (was normal und
erwartet ist und der Art entspricht, wie jede andere Änderung in diesem Projekt
gespeichert wird) – nicht aber die FreeRTOS-Repositories.

## Aktueller Zielzustand (Referenz)

| Ebene | Pfad | Remote-URL | Fixiert auf (Pin) |
| --- | --- | --- | --- |
| 1 (unsere `.gitmodules`) | `freertos` | `https://github.com/FreeRTOS/FreeRTOS-Kernel` | Tag `V11.3.3` = Commit `89592801dd8b73329a7583719b7e3567b50910e5` |
| 2 (`freertos/.gitmodules`) | `portable/ThirdParty/Community-Supported-Ports` | `https://github.com/FreeRTOS/FreeRTOS-Kernel-Community-Supported-Ports` | `bae4c7aa19009825ba48071a8fe25dcb8be84880` |
| 2 (`freertos/.gitmodules`) | `portable/ThirdParty/Partner-Supported-Ports` | `https://github.com/FreeRTOS/FreeRTOS-Kernel-Partner-Supported-Ports` | `fccbbce9bd7e227ee211b01fdbbcf133dc3a474a` |

Die beiden verschachtelten Commits der Ebene 2 wurden **nicht von uns selbst
ausgewählt oder festgelegt** – es sind genau diejenigen Commits, auf die der
`V11.3.3`-Tag-Commit von `FreeRTOS-Kernel` bereits als eigene verschachtelte
Gitlinks verweist. Durch das Auschecken von `V11.3.3` und ein rekursives
Submodule-Update werden diese automatisch abgerufen; eine manuelle Auswahl
dieser beiden Hashes ist weder nötig noch ratsam.

Ausgangspunkt dieser Anleitung (ein unveränderter Upstream-Klon von `debugprobe`
*vor* jeglichen eigenen Änderungen): `freertos` ist fixiert auf
`682f0515c984da0ef283b12e99791e5ab7b41034` (keine verschachtelten Submodule –
dieser Mechanismus existierte bei diesem Commit noch nicht; die
RP2350-Unterstützung wurde erst später in die Historie von `FreeRTOS-Kernel`
aufgenommen).

## Schritt-für-Schritt-Anleitung

Ausführen im Hauptverzeichnis des Repositories (`link3cdc-on-pico2` oder in einem
frischen, unveränderten `debugprobe`-Checkout, falls von Grund auf reproduziert
wird):

```powershell
# 1. Sicherstellen, dass das Submodule-Verzeichnis befüllt ist (tut nichts, falls bereits erledigt)
git submodule update --init freertos

# 2. In das Submodule wechseln und alle Tags vom zugehörigen Remote abrufen
cd freertos
git fetch --tags origin

# 3. Ziel-Release-Tag auschecken (Detached HEAD – dies ist bei einem Submodule normal
#    und erwartet; hier KEINEN lokalen Branch erstellen oder verfolgen)
git checkout V11.3.3

# 4. freertos/ befindet sich nun auf V11.3.3, welches eine EIGENE .gitmodules mit den
#    beiden verschachtelten ThirdParty-Ports besitzt. Diese INNERHALB von freertos/
#    initialisieren (wichtig: vor dem Zurückwechseln ausführen – derselbe Befehl aus dem
#    Hauptverzeichnis heraus würde freertos/ auf den ALTEN Pin zurücksetzen, da dort der
#    noch nicht aktualisierte Gitlink aus dem Index des äußeren Repositories gelesen wird)
git submodule update --init --recursive

# 5. Prüfen, ob die Pins mit der obigen Zielzustandstabelle übereinstimmen (in freertos/ ausführen)
git submodule status

# 6. Zurück ins Hauptverzeichnis: neuen Pin im eigenen Repository festhalten
#    (dies ist der einzige Commit, der tatsächlich erstellt/gepusht werden muss –
#    und zwar nach link3cdc-on-pico2, nicht in ein FreeRTOS-Repository)
cd ..
git add freertos
git submodule status
git commit -m "freertos: bump submodule to V11.3.3 (RP2350 FreeRTOS support)"
```

Der Befehl `git submodule status` aus Schritt 6 (im Hauptverzeichnis ausgeführt)
sollte exakt Folgendes ausgeben:

```text
 89592801dd8b73329a7583719b7e3567b50910e5 freertos (V11.3.3)
```

und innerhalb von `freertos/`:

```text
 bae4c7aa19009825ba48071a8fe25dcb8be84880 portable/ThirdParty/Community-Supported-Ports (bae4c7a)
 fccbbce9bd7e227ee211b01fdbbcf133dc3a474a portable/ThirdParty/Partner-Supported-Ports (fccbbce)
```

Ein führendes Leerzeichen (kein `+` und kein `-`) bedeutet, dass der
ausgecheckte Commit exakt mit dem hinterlegten Pin übereinstimmt – genau das
ist vor dem Commit in Schritt 6 gewünscht.

Anschließend reproduziert ein einfaches `git clone` + `git submodule update --init --recursive`
von `link3cdc-on-pico2` von überall aus automatisch exakt diesen Zustand –
niemand muss die Schritte 2–4 jemals wiederholen; diese dienen nur zum *Ändern*
des Pins (z. B. bei einem künftigen Upgrade auf eine neuere FreeRTOS-Version).

## Optional, aber empfohlen: Ein lokales, GitHub-unabhängiges Backup

Das oben beschriebene Vorgehen schützt vor einem Risiko (dem versehentlichen
Fixieren eines falschen Commits), nicht jedoch vor einem anderen: Sollte
`FreeRTOS/FreeRTOS-Kernel` (oder eines der verschachtelten `*-Ports`-Repositories)
diesen spezifischen Commit jemals per Force-Push überschreiben, löschen oder
verlieren, würde ein frischer Klon von `link3cdc-on-pico2` an anderer Stelle
diesen Commit nicht mehr abrufen können. Ihre *bestehenden* lokalen Klone haben
die Objekte zwar bereits zwischengespeichert (in `.git/modules/freertos/...`),
dies stellt jedoch keine gezielte Datensicherung dar.

Für ein echtes, GitHub-unabhängiges lokales Backup (einmalige Einrichtung,
keinerlei Push an Dritte):

```powershell
mkdir X:\git-mirrors
git clone --mirror https://github.com/FreeRTOS/FreeRTOS-Kernel `
    X:\git-mirrors\FreeRTOS-Kernel.git
git clone --mirror https://github.com/FreeRTOS/FreeRTOS-Kernel-Community-Supported-Ports `
    X:\git-mirrors\FreeRTOS-Kernel-Community-Supported-Ports.git
git clone --mirror https://github.com/FreeRTOS/FreeRTOS-Kernel-Partner-Supported-Ports `
    X:\git-mirrors\FreeRTOS-Kernel-Partner-Supported-Ports.git
```

`--mirror` lädt **alle** Branches, Tags und Objekte (nicht nur den einen von
uns genutzten Commit) in ein gewöhnliches lokales Repository-Verzeichnis, das
sich vollständig in Ihrem Besitz befindet. Um dieses später anstelle von GitHub
zu verwenden (nur erforderlich, falls GitHub für diese spezifischen Repositories
jemals nicht erreichbar sein sollte), leiten Sie die URL einmalig global über
die Git-Konfiguration um (dies verändert `.gitmodules` nicht und bleibt rein
lokal auf Ihrem Rechner):

```powershell
git config --global url."X:/git-mirrors/FreeRTOS-Kernel.git".insteadOf `
    "https://github.com/FreeRTOS/FreeRTOS-Kernel"
```

(für jedes gespiegelte Repository wiederholen). Entfernen Sie dieselbe Zeile
wieder, um zu GitHub zurückzuwechseln. Führen Sie `git clone --mirror ...`
regelmäßig erneut aus (z. B. immer dann, wenn Sie den Pin wieder aktualisieren),
um den lokalen Mirror aktuell zu halten – dies ist ressourcenschonend und
vollständig inkrementell.

## Weiterer eingebundener Drittanbieter-Code: `CMSIS_DAP` (kein Submodule)

`CMSIS_DAP/` ist **kein** Git-Submodule (kein Gitlink; `git ls-tree HEAD CMSIS_DAP`
zeigt ein gewöhnliches `040000 tree`, kein `160000 commit`). Es handelt sich um
eine *einfache eingebundene Kopie („vendored copy“)* der CMSIS-DAP-Firmware-Quellen,
genau so, wie auch das Upstream-Projekt `debugprobe` sie führt (früher wurde
dies über ein `CMSIS_5`-Submodule eingebunden, welches Upstream zugunsten einer
direkten Kopie entfernt hat – Commits `d91503b`/`c8d5b55`/`9f44aa7`). Hier gibt
es keinen Pin oder Commit-Hash zu aktualisieren – eine Prüfung auf lokale
Abweichungen bedeutet lediglich einen direkten Verzeichnisvergleich (Diff) mit
einem Referenz-Checkout von Upstream-`debugprobe`.

Geprüft am 31. Mai 2026 (`debug3CDC-onPico2`) gegen einen lokalen Upstream-Klon
auf Commit `93c95e4`: **identisch, keine lokalen Änderungen** (dieselben 48 Dateien,
Byte für Byte).

```powershell
# Vergleich unseres CMSIS_DAP/-Verzeichnisses mit einem Referenz-Checkout von Upstream-debugprobe
# (<path-to-upstream-debugprobe-clone> entsprechend anpassen)
git diff --no-index <path-to-upstream-debugprobe-clone>\CMSIS_DAP CMSIS_DAP
# Keine Ausgabe + Exit-Code 0 => identisch. Nicht-leere Ausgabe => lokale Änderungen vorhanden.
```