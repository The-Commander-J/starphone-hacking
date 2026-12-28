StarPhone Hacking („Override“): Hacking-Minispiel für Schlösser, als App für StarPhone Pro Max.

Neu in 0.9.0:
- Maussteuerung wie im StarPhone: Der Zeiger wählt Knöpfe und Optionen, ein Klick nimmt sie; auch die Hinweise am unteren Rand lassen sich anklicken und nennen die Maustasten, solange die Maus benutzt wird
- Alle vier Hacks mit der Maus: Code im Raster anklicken, Leitungsstück mit einem Klick drehen, Wort oder Klammerpaar im Speicher-Dump anklicken, Fragmente im Datenstrom abgreifen, Wörter im Programm ersetzen und den Probelauf starten
- Die Hinweise am unteren Rand schreiben die Pfeile wie die anderen Apps

Neu in 0.8.10:
- Optionsseite: Die Optionen stehen jetzt direkt unter dem Kopf (vor den Release Notes), ↓ wählt sofort die erste Option
- Neuer Abschnitt „USER MANUAL“ unter den Optionen (Digipick-Weg nach Fertigkeit, MANUAL MODE und der Watchdog-Alarm), danach die Release Notes wie bisher
- Hinter der letzten Option liest ↓ weiter bis zum Seitenende, ↑ führt zurück in die Optionen

Neu in 0.8.9:
- Alarmleiste im Hack: ein eigenes Band zwischen Zielfragment/Segmenten und dem Datenstrom, mit rotem Rand, „ALARM · SICHERHEITSPEGEL“, 24 schrägen Segmenten (Marken bei 25/50/75 %) und dem Stand in Prozent; ausgelöst: „ALARM AUSGELÖST“, alle Segmente voll und blinkend
- Die rote Linie unter dem Kopf entfällt
- Datenstrom und Programm dafür etwas gestaucht (Karten niedriger), die unterste Kachelreihe bleibt angeschnitten wie bisher

Neu in 0.8.8:
- Zu niedriger Sicherheits-Rang: rotes Warndreieck und zwei Zeilen „Sicherheit Rang 2 nötig. / Manuelle Überbrückung notwendig.“ links neben dem Modell
- Der Alarm des manuellen Wegs gilt jetzt für alle Schlösser gemeinsam und ist nur noch im Hack (und dessen Ergebnis) zu sehen

Neu in 0.8.7:
- Fertigkeit „Sicherheit“ wie im Spiel: Mit Digipick braucht Fortgeschritten Rang 1, Experte Rang 2, Meister Rang 3. Reicht der Rang nicht, ist „Hack starten“ gesperrt („Sicherheit Rang 2 nötig. Manuell geht es trotzdem.“) und „Manuell“ vorgewählt
- Alarm beim manuellen Weg: Jeder gescheiterte oder abgebrochene Versuch füllt den Alarm des Schlosses (Anfänger 25 %, Fortgeschritten 34 %, Experte 50 %, Meister 100 %); er leert sich in etwa 3 Minuten (eine Spielstunde). Angezeigt als rote Linie unter dem Kopf, schraffiert der nächste Versuch
- Ist der Alarm voll, verhalten sich bis zu 8 Personen im Umkreis von 20 m um das Schloss so, als hätten sie dich beim unbefugten Betreten erwischt (Actor.SendTrespassAlarm); Kopfgeld gibt es dabei nach den Regeln des Spiels. Ohne Leute in der Nähe passiert nichts

Neu in 0.8.6:
- Neuer Optionsbildschirm im Stil einer Szene-Release-Note (.nfo): „OVERRIDE“ als schattiertes Blocklogo, „OVERLORD · i own the system“, Release Notes und darunter die Optionen; ↑ ↓ blättert und wählt, ← → (oder Enter) ändert, Rücktaste zurück
- Auch „Einstellungen > App-Einstellungen“ öffnet diesen Bildschirm
- Die Optionen „Zeitlimit“ und „Digipicks verbrauchen“ entfallen: Hacks laufen immer auf Zeit, ein Versuch kostet immer einen Digipick (der manuelle Weg weiterhin keinen)
- Text in Festbreitenschrift (Consolas aus Windows, sonst Lucida Console / Courier New)

Neu in 0.8.5:
- Gesperrte Schlösser: Die drei allgemeinen Hinweiszeilen unter dem Grund entfallen

Neu in 0.8.4:
- Testmenü entfernt (die Taste ↑ hat in der App keine Funktion mehr)
- Der manuelle Weg (Datenstrom) spielt sich zwei Schlossstufen schwerer als das Schloss: Anfänger → Experte, Fortgeschritten → Meister, Experte und Meister bleiben Meister; die Stufenanzeige oben zeigt während des Hacks die gespielte Stufe

Neu in 0.8.3:
- Leitungsnetz im neuen Stil „Steckplätze“: dezente Kacheln mit vier Anschlüssen am Rand (die benutzten leuchten), ein kleiner Chip in der Mitte und Doppelleitungen; wo Strom fließt, laufen Datenpakete ruhig von IN weg

Neu in 0.8.2:
- Übergang Scan → Ziel: Der Modellrahmen bleibt stehen, darin baut sich direkt das Drahtgitter auf
- Ziel verloren: Das Drahtgitter zerfällt mit Störstreifen und rotem Flackern („ZIEL VERLOREN · VERBINDUNG ABGEBROCHEN · SIGNAL VERLOREN“), dann kehrt der Scan im selben Rahmen zurück, ohne dass sich das Fenster neu aufklappt
- Optionen über einen Zahnrad-Button ganz rechts in der Button-Zeile (Scan: Enter; Ziel: ← → bis zum Zahnrad, dann Enter); die Taste ↓ für die Einstellungen entfällt
- Digipicks werden nur noch als „Digipicks 3“ bzw. „3“ angezeigt

Neu in 0.8.1:
- Scanner: ruhig und flach, solange nichts anvisiert ist; die Umgebung brummt nur leise mit
- Schaut man direkt auf ein Objekt ohne hackbares Schloss (bis 3,5 m), schlägt sein Band laut, pulsierend und mit Oberton aus, Welle und Ring werden schneller; unten steht in Gelb/Rot „MÖBEL · UNGÜLTIGES ZIEL“

Neu in 0.8.0:
- Scanner reagiert auf die Umgebung: Türen, Container, Terminals, Möbel, Bauteile, Personen, Mechaniken und verschlossene Dinge außerhalb der Reichweite erzeugen je eigene Ausschläge, je nach Nähe und Blickrichtung; nie vollständig, immer „kein Schloss“
- Drei Anzeigen für den Modellrahmen, wählbar in den Einstellungen („Scanner-Anzeige“): Frequenz, Wasserfall, Ringspektrum; „Muster“ zeigt weiter die Geisterbilder
- Keine Skriptlast: Die Umgebung wird im selben Durchlauf gelesen, der ohnehin nach Zielen sucht (C++, kein Papyrus), und nur, wenn kein Ziel erfasst ist

Neu in 0.7.11:
- Scanbildschirm öffnet sich mit Animation: Das Fenster klappt nach unten auf, Texte entschlüsseln sich, Zeilen erscheinen nacheinander, der Modellrahmen öffnet sich
- Neuer Aufbau des Scanbildschirms: Zielkarte oben und Modellrahmen rechts an derselben Stelle wie in der Zielansicht
- Modellrahmen sucht: Geisterbilder von Tür, Container und Terminal bauen sich nacheinander auf, drehen sich und zerfallen („MUSTER: TÜR“ …), dazu flimmerndes Rauschen

Neu in 0.7.10:
- Datenstrom schneller: Eine neue Seite kommt alle 10 s (Anfänger), 8 s (Fortgeschritten), 6,5 s (Experte) oder 5 s (Meister)
- Richtig abgegriffene Fragmente leuchten grün auf und bleiben grün markiert

Neu in 0.7.9:
- Datenstrom: Im Takt werden alle Kacheln auf dem Schirm auf einmal ersetzt (der Strom gleitet eine ganze Seite weiter), dazwischen steht alles still
- Zielansicht baut sich nach dem Erfassen auf: Name und Werte entschlüsseln sich aus Zufallszeichen, die Zeilen erscheinen nacheinander, der Modellrahmen öffnet sich, die Buttons gleiten zuletzt herein

Neu in 0.7.8:
- Drahtgitter füllen den Rahmen wieder ganz aus, mit ihren echten Proportionen (ein flacher Waffenkoffer bleibt flach)
- Türen haben eine feste Dicke von 15 cm: Ihre Begrenzungen enthalten oft den Schwenkbereich
- Seitenschleusen (Backbord, Steuerbord) werden eckig gezeichnet, nur Front- und Heckschleusen rund
- Datenstrom: Die Kacheln stehen still und sind lesbar, dann gleiten alle zugleich eine Kachel weiter
- Scanlines auf allen Bildschirmen und in allen Animationen

Neu in 0.7.7:
- Zielerfassung: Türrahmen und Wandstücke, die eine Tür umschließen, verdecken die Tür nicht mehr
- Zielerfassung: Der Blick nach oben oder unten zählt jetzt (die Neigung kommt von der Kamera), so lassen sich auch Kisten am Boden anvisieren
- Log: Was ein Ziel verdeckt, steht mit Typ und Größe im Log

Neu in 0.7.6:
- Drahtgitter in einem gemeinsamen Maßstab: Bisher wurde jedes Modell auf den Rahmen gestreckt, eine kleine Kiste sah so groß aus wie eine große; jetzt füllen nur Objekte ab 2,4 m den Rahmen, kleinere erscheinen entsprechend kleiner

Neu in 0.7.5:
- Zielerfassung: Die Blicklinie muss die Begrenzungsbox des Objekts wirklich treffen (bis 2,5 m), statt nur grob in die Richtung zu zeigen
- Das vorderste Objekt gewinnt: eine verschlossene Tür verdeckt den Spind dahinter
- Was im Weg steht (Wände, Türen, Kisten, Möbel), verdeckt das Ziel
- Log: rohe Begrenzungswerte und Maßstab jedes Ziels (zum Prüfen der Drahtgitter-Maße)

Neu in 0.7.4:
- Drahtgitter: Terminals als futuristischer Laptop (flaches Unterteil mit Tastaturfeld und Touchpad, aufgeklappter Deckel mit Bildschirm, alles mit Schrägen)
- Runde Türen ohne eckigen Rahmen: dicker runder Rahmen mit Bolzen, Tür mit Nabe und Speichen

Neu in 0.7.3:
- Drahtgitter: Kisten und Terminals mit abgeschrägten Kanten
- Runde Türen (Schleusen, Luken) bekommen ein eigenes Modell: schwerer Rahmen, runde Öffnung, Tür mit Nabe, Speichen und Bolzen; erkannt am Modellnamen im Spiel (z. B. „Airlock“, „Hatch“) oder an fast gleicher Breite und Höhe

Neu in 0.7.2:
- Drahtgitter: Die Kamera schaute versehentlich schräg von unten; jetzt sieht man das Objekt wie gedacht schräg von oben, die Perspektive stimmt

Neu in 0.7.1:
- Drahtgitter: geglättete, gerade Linien statt Treppenstufen, schwächere Perspektive (Kisten wirken nicht mehr verzogen)
- Zielansicht: das Modell dreht sich flüssig (25 Bilder pro Sekunde)
- Datenstrom: die Spalten gleiten jeweils ein Viertel Kachel weich weiter und stehen dann kurz still; flüssiger, der Text bleibt die meiste Zeit scharf

Neu in 0.7.0:
- Zielansicht: rechts das Objekt als drehendes Drahtgittermodell (Tür, Container, Terminal, sonst ein Kasten), gestreckt auf die echten Maße aus dem Spiel; beim Erfassen läuft eine Scan-Ebene hoch und baut es Kante für Kante auf; darunter Breite, Höhe und Tiefe
- Die Infos zum Objekt stehen links daneben

Neu in 0.6.1:
- Datenstrom: größere Kacheln mit größerer Schrift, kleinere Abstände; die Spalten laufen in kurzen Schritten und stehen dazwischen still, damit der Text beim Bildlauf nicht verschmiert
- Zielansicht: Knopf „Manuell“ neben „Hack starten“ (mit ← → wählen, Enter startet); ohne Digipicks ist „Manuell“ vorgewählt
- Digipicks werden direkt im Spiel gezählt und abgezogen: keine App-Erlaubnis mehr nötig
- Anzeige der Digipicks im Inventar in der Zielansicht und beim Scannen

Neu in 0.6.0:
- Neues Spiel „Datenstrom“: der manuelle Weg für jedes Schloss, ohne Digipick (→ in der Zielansicht, auch im Testmenü)
- Stufe 1: drei Spalten mit lesbaren Sicherheits-Codefragmenten laufen nach oben; das Fenster läuft mit und springt am Rand zum nächsten Fragment; drei Zielfragmente nacheinander abgreifen; ICE ist rot und mit roten Balken verdeckt, Doppelgänger unterscheiden sich in Kennung und Code
- Übergang: die drei gefundenen Fragmente kommen aus den Segmenten, reihen sich auf, wachsen zum Programm und entschlüsseln sich
- Stufe 2 „Code umschreiben“: Wörter im Programm ersetzen, bis ein Probelauf das Schloss öffnet, ohne Alarm und ohne Spur; drei verschiedene Programme (Firewall/Tür, Tresor/ICE, Login/Sperre); Schreibrechte, Probeläufe und Zeit je Stufe

Neu in 0.5.1:
- Zusammenfassung: nur noch „Beenden“ (Enter oder Zurück) – zurück zum Scan bzw. ins Testmenü; wer das Handy wegsteckt, sieht beim nächsten Öffnen wieder den Scan
- Speicher-Dump: die Auswahl tippt sich in die Eingabezeile ein

Neu in 0.5.0:
- Sieg: eigene Animation – Lichtblitz, ein Strahl schaltet die Oberfläche frei, Ringe, das Schloss springt auf („Zugriff gewährt“), dann die Zusammenfassung
- Speicher-Dump: Der Hinweis heißt jetzt „x/7 an der Stelle“ (er zählt Buchstaben an derselben Position, nicht im Wort); 0 Treffer rot, sonst grün
- Code-Raster: Der Cursor bleibt nach dem Übernehmen auf dem gewählten Feld

Neu in 0.4.0:
- Scanlines im Hintergrund auf den Zeilen des StarPhone (jede vierte Bildschirmzeile, unter der Statusleiste versetzt, wie in SquadLink)
- Zielansicht: „Security“ statt „Minispiel“
- Code-Raster: keine Codes mehr doppelt hintereinander (weder im Raster noch in den Sequenzen); je Stufe mehr Codes, längerer Puffer und längere Sequenzen, ab Experte eine dritte Bonus-Sequenz
- Speicher-Dump: Text in Lila, der Trefferhinweis (z. B. 3/7) in Grün
- Leitungsnetz: gewähltes Feld mit hellem Rahmen und pulsierenden Eckklammern; höhere Stufen größer und verwinkelter (bis 8×6 mit drei Knoten, mehr T-Stücke, knapperer Bonus); Energie fließt Feld für Feld in neu verbundene Leitungen, der verbundene Pfad leuchtet
- Scheitern: das Design wird rot, Alarm, wachsende Glitches, „Zugriff abgewehrt“, dann klappt das Bild zusammen; die Zusammenfassung bleibt rot
- Manuelles Trennen zeigt die Zusammenfassung ohne Abwehr-Animation

Neu in 0.3.0:
- Neues Minispiel „Leitungsnetz“ für Türen: Leitungsteile drehen, bis der Strom alle Knoten erreicht; ab Stufe Experte zwei Knoten
- Spiele je Objekt: Türen Leitungsnetz, Terminals Speicher-Dump, Container Code-Raster; alle drei im Testmenü
- Hackstart: nach dem Verbindungsfenster baut sich die Oberfläche auf, je Spiel anders (Raster Zeile für Zeile, Speicher-Dump Zeile für Zeile getippt, Leitungen als Welle)
- Scan: großes Radar mit Sweep, Puls und Echos, laufende Statusleiste, Scanstrahl über dem Bild, „Live-Scan aktiv“ auch bei erfasstem Ziel
- Glitches und Scanlines erst ab Hackstart
- Zurück (Trennen) geht auch während des Aufbaus

Neu in 0.2.0:
- Neues Minispiel „Speicher-Dump“ für Terminals: Passwort unter gleich langen Wörtern finden, falsche Wörter zeigen die Treffer an der richtigen Stelle, Klammerpaare löschen Attrappen oder füllen Versuche auf
- Animationen: Eingaben tippen sich ins Protokoll, gelöschte Wörter zerfallen, verlorene Versuche blinken rot
- Testmenü (↑ in der Zielansicht): Minispiel und Schlossstufe wählen und ohne Ziel spielen, ohne Kosten
- Türen und Container behalten das Code-Raster
- Korrektur: „Anfänger“ wurde als „AnfÄnger“ angezeigt

Neu in 0.1.5:
- Echtzeit-Scan: Solange die App offen ist, sucht sie laufend (alle 0,4 s) nach verschlossenen Objekten im Blickfeld; kein Enter mehr zum Neu-Scannen
- Erfassungs-Animation: Kommt ein Ziel ins Blickfeld, schließen sich Eckklammern um die Zielkarte, eine Scanlinie läuft darüber, dazu ein kurzer Ton und Vibration („ZIEL ERFASST“)
- Kurz wegschauen verliert das Ziel nicht sofort, erst nach zwei Fehltreffern
- „Kein Ziel“ zeigt einen laufenden Radar-Scan
- Weniger Log-Zeilen: Die Zielsuche schreibt nur noch, wenn sich das Ziel ändert

Neu in 0.1.4:
- Zielsuche: Die Liste der Objekte einer Zelle liegt in der aktuellen Spielversion an anderer Stelle als in CommonLibSF; die App sucht sie jetzt selbst (und merkt sich die Stelle). Jedes Objekt wird einzeln geschützt gelesen

Neu in 0.1.3:
- Schlossstufen und Skriptaufruf nach dem Starfield Creation Kit Wiki: Stufen 1–25 / 26–50 / 51–75 / 76–100, Sonderschlösser 101 und 251–255; `Lock` mit allen drei Parametern (auch verbundene Schlösser wie Doppeltüren)

Neu in 0.1.2:
- Absturz beim Öffnen abgefangen: Zielsuche und Aufschließen laufen geschützt; ein Fehler in den Spieldaten landet im Log (mit dem Schritt, an dem es hakt), statt das Spiel zu beenden
- Mehr Log-Zeilen bei der Zielsuche

Neu in 0.1.1:
- Schlossstufe: versteht auch die Zahlen des Spiels (0, 25, 50, 75, 100 wie bei `lock 50` in der Konsole); der Rohwert steht im Log

Neu in 0.1.0 (erste Testversion):
- Ziel erkennen: das verschlossene Objekt vor dir (Tür, Container, Terminal, bis ca. 4,5 m)
- Minispiel „Code-Raster“: Codes abwechselnd aus Zeile und Spalte in den Puffer holen, Sequenzen bilden
- Sequenz 1 öffnet das Schloss, Sequenz 2 spart den Digipick
- Schwierigkeit nach Schlossstufe (Anfänger bis Meister), Zeitlimit abschaltbar
- Schlösser mit Schlüssel, „unzugänglich“ oder Terminal-Steuerung bleiben zu
- Violettes Design mit Scanlines und kurzen Glitches (abschaltbar)
