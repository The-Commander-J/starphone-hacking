# StarPhone Hacking („Override“)

Ein Hacking-Minispiel als App für die Starfield-Mod [StarPhone Pro Max](https://www.nexusmods.com/starfield/mods/18959).
Schau auf eine verschlossene Tür, einen Container oder ein Terminal, öffne **Override** auf dem Handy und knacke das
Schloss im Minispiel. Der Digipick des Spiels bleibt daneben ganz normal nutzbar.

Die App ist ein eigenes SFSE-Plugin (`StarPhoneHacking.dll`). Sie nutzt die App-Schnittstelle des Handys
([`include/StarPhoneAPI.h`](include/StarPhoneAPI.h), aus dem [Repo der Mod](https://github.com/Stevenzsc/starfield-phone)
übernommen).

> **Testversion 0.5.1.** Zielerkennung und Aufschließen sind im Spiel noch nicht erprobt. Bitte mit einem Spielstand
> testen, den du nicht brauchst, und `StarPhoneHacking.log` mitschicken.

## Voraussetzungen

- Starfield mit [SFSE](https://www.nexusmods.com/starfield/mods/106)
- StarPhone Pro Max (mit ihren eigenen Voraussetzungen)

## Installation

ZIP aus den Releases (oder dem Build-Artefakt) in den Starfield-Ordner entpacken oder mit MO2 / Vortex als Mod
installieren:

```
Data\SFSE\Plugins\StarPhoneHacking.dll
```

## So geht's

1. Direkt vor ein verschlossenes Objekt stellen und darauf schauen (bis ca. 2,5 m).
2. Handy raus, **Override** öffnen. Die App scannt laufend das Blickfeld und erfasst das Ziel von selbst, mit Schlossstufe und was der Versuch kostet.
3. Mit ← → zwischen **Hack starten** (mit Digipick) und **Manuell** (Datenstrom, ohne Digipick) wählen, **Enter** startet.

**Code-Raster:** Hole Codes in den Puffer, abwechselnd aus der aktiven Zeile und Spalte. Der erste Code kommt aus der
obersten Zeile, danach bestimmt jeder Code, wo du als Nächstes wählst. Bilde im Puffer die Sequenzen (sie dürfen sich
überlappen):

| Sequenz | Wirkung |
|---|---|
| Schloss öffnen (Pflicht) | Das Objekt wird entsperrt |
| Digipick behalten (Bonus) | Der Versuch kostet keinen Digipick |

Die erste und die zweite Sequenz sind immer zusammen erreichbar. Je höher die Schlossstufe, desto größer das Raster,
länger die Sequenzen und kürzer die Zeit.

**Speicher-Dump (Terminals):** Im Speicherauszug stecken mehrere Wörter gleicher Länge, eines davon ist das Passwort.
Ein falsches Wort kostet einen Versuch und zeigt, wie viele Buchstaben an derselben Stelle stehen wie im Passwort (z. B. 3/7). Buchstaben, die nur irgendwo im Passwort vorkommen, zählen nicht.
Ein Klammerpaar in einer Zeile, etwa `[..]` oder `<..>`, löscht ein falsches Wort oder füllt die Versuche wieder auf.
Vier Versuche; mit höchstens zwei Fehlern bleibt der Digipick erhalten.

**Leitungsnetz (Türen):** Drehe die Leitungsteile, bis Strom von der Quelle links zu allen Knoten fließt (rechts, ab
Stufe Fortgeschritten auch einer unten, auf Meister drei). Leitungen mit Strom leuchten, Pulse laufen von der Quelle aus. Wer mit wenigen Drehungen
auskommt (Anzeige „Bonus bis …“), behält den Digipick. Je höher die Stufe, desto größer das Netz.

**Datenstrom (manuell, jedes Schloss, ohne Digipick):** Zwei Stufen. Er spielt sich zwei Schlossstufen schwerer als das
Schloss selbst (Anfänger → Experte, ab Fortgeschritten → Meister).
1. Drei Spalten mit Code-Fragmenten laufen nach oben. Schiebe das Fenster auf das gesuchte Zielfragment (Kennung und
   Code oben im Streifen) und greife es mit Enter ab, dreimal nacheinander. ICE (rot verdeckt) und Doppelgänger mit
   fast gleicher Kennung kosten einen Versuch.
2. Die drei Fragmente ergeben ein kleines Sicherheitsprogramm. Gepunktet unterstrichene Wörter lassen sich ersetzen
   (z. B. `CLOSED` → `OPENED`, `OFFICER` → `GUEST`). Ziel: Schloss offen, kein Alarm, keine Spur. Ein Probelauf zeigt
   Zeile für Zeile, was der Code tut. Schreibrechte (gleichzeitig geänderte Wörter) und Probeläufe sind begrenzt.

| Ansicht | Tasten |
|---|---|
| Ziel | Der Scan läuft von selbst mit; ← → wählt „Hack starten“ oder „Manuell“, Enter startet, Zahnrad (ganz rechts) öffnet die Optionen, Zurück verlässt die App |
| Code-Raster | ← → bzw. ↑ ↓ wählen in der aktiven Zeile / Spalte, Enter übernimmt, Zurück trennt (mit Rückfrage) |
| Speicher-Dump | ← → ↑ ↓ bewegen (Wörter werden als Ganzes gewählt), Enter gibt ein, Zurück trennt |
| Leitungsnetz | ← → ↑ ↓ wählen ein Feld, Enter dreht es im Uhrzeigersinn, Zurück trennt |
| Datenstrom | Stufe 1: ← → ↑ ↓ Fenster, Enter greift ab. Stufe 2: ← → ↑ ↓ Wort, Enter öffnet die Auswahl (↑ ↓, Enter setzt ein, ← bricht ab) bzw. startet den Probelauf |
| Ergebnis | Enter oder Zurück beendet und führt zurück zum Scan |

Steckst du das Handy weg, pausiert der Hack.

**Nicht hackbar** sind Schlösser, die einen Schlüssel brauchen, „unzugänglich“ sind oder von einem Terminal gesteuert
werden. So bleiben Quests unberührt.

**Einstellungen** (in der App über das Zahnrad oder unter *Einstellungen > App-Einstellungen*): eine Seite im Stil
einer .nfo-Datei; ↑ ↓ blättert bis zu den Optionen und wählt dann, ← → ändert. Optionen: Effekte (Scanlines, Glitches),
Sprache, Scanner-Anzeige. Zeitlimit und Digipick-Verbrauch sind immer an.

## Schnell testen

Konsole öffnen, einen Behälter oder eine Tür anklicken und `lock 50` eingeben (25 / 50 / 75 / 100 = Anfänger bis
Meister). Mit `unlock` wieder öffnen, Digipicks mit `player.additem 0000000A 5`.

## Grenzen (0.1.x)

- Die Fertigkeit „Sicherheit“ wird über den Perk `Skill_Security` gelesen (sonst über den Namen); fehlt er, ist jede Stufe erlaubt. Der manuelle Weg ist immer offen.
- Kein Einbruch, keine EP: Das Aufschließen über die App meldet keine Straftat und gibt keine Erfahrung.
- Digipicks werden direkt im Spiel gezählt und mit der Spielfunktion RemoveItem abgezogen; eine App-Erlaubnis ist nicht nötig.
- Alle Objektarten nutzen das Code-Raster. Je Art ein eigenes Minispiel ist vorbereitet (`MakeMiniGame` in
  `src/core/codegrid_game.cpp`).

## Wie es im Spiel funktioniert

- **Ziel:** die verschlossenen Referenzen der aktuellen Zelle; gewählt wird die, die am nächsten an der Blickrichtung
  liegt. Ob das Spiel in Metern oder in alten Bethesda-Einheiten rechnet, erkennt die App beim ersten Treffer.
- **Schloss:** aus den Zusatzdaten der Referenz (`ExtraLock`), Art aus dem Basisobjekt (Tür, Container, Terminal).
- **Aufschließen:** über die Skriptfunktion des Spiels `ObjectReference.Lock(false)` (damit es im Spielstand bleibt),
  dazu wird das Schloss sofort freigegeben.

## Bauen (Windows)

Benötigt: Visual Studio 2022 (C++-Workload) und [xmake](https://xmake.io) 3.0 oder neuer.

```
git clone --recursive https://github.com/The-Commander-J/starphone-hacking
cd starphone-hacking
xmake config -y --mode=releasedbg --toolchain=msvc
xmake build StarPhoneHacking
```

Tests (ohne Spiel; schreiben Bilder aller Ansichten in den Ordner):

```
xmake build HackTest
xmake run HackTest %TEMP%\hack-scratch
```

## Aufbau

```
include/StarPhoneAPI.h     Schnittstelle des Handys (Version 1)
src/plugin.cpp             SFSE-Plugin: API, App registrieren, Spielstände
src/game.*                 Ziel finden und aufschließen (CommonLibSF)
src/core/                  ohne Spiel- und Windows-Header, daher testbar:
  target.h                 Ziel, Schlossstufen, Schnittstelle zum Spiel
  minigame.h               Schnittstelle der Minispiele, welches Spiel für welche Objektart
  codegrid.*               Regeln des Code-Rasters
  codegrid_game.cpp        Code-Raster als Minispiel mit Zeichnung
  style.* / draw.*         Look (Panels, Schrägen, Scanlines, Glitches) und Ansichten
  canvas.* / util.*        Zeichnen mit den Schriften des Handys, Helfer (aus StarPhone Notes)
  app.*                    die App: Ansichten, Tasten, Digipicks, Einstellungen
test/hack_test.cpp         Tests mit simuliertem Handy und Spiel
```
