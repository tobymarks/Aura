# Aura für Adelboden

Das Display zeigt Modellwerte von Open-Meteo für die Außenluft in zwei Metern Höhe. Die Ortsmitte von Adelboden (46.49142, 7.56031, rund 1328 m) ist der Standard bei leerem Speicher. Gespeicherte Einstellungen haben Vorrang. Bei einer Wohnung am Hang können Höhe, Sonneneinstrahlung und Kaltluft im Tal zu Abweichungen führen.

Die große Zahl zeigt Zehntelgrade. „Stand“ gibt die Ortszeit des Wetterwerts an. „Jetzt“ rundet denselben Wert auf ganze Grad. Die weiteren Stunden zeigen die Prognose. Im Normalbetrieb erfolgt der Abruf alle zehn Minuten.

## Lesbarkeit am Aufstellort

Oben bei der Temperatur gedrückt halten, bis der Hintergrund wechselt. Ein kurzer Tipp öffnet die Einstellungen. Über „Hell“ oder „Dunkel“ in der Titelleiste lässt sich die jeweils andere Ansicht ebenfalls wählen. Die Auswahl bleibt nach einem Neustart erhalten. Der Helligkeitsregler wirkt sofort. Zum Speichern „Schließen“ antippen. Der Nachtmodus bleibt unabhängig davon aktiv, wenn er eingeschaltet ist.

Die dunkle Ansicht verwendet weiße Schrift auf sehr dunklem Blau, die helle Ansicht fast schwarze Schrift auf Weiß. Beide verwenden einfarbige Flächen. Der rechnerische Kontrast der Hauptschrift in der Vorhersage steigt von etwa 3:1 auf über 16:1. Die Angaben beziehen sich auf die RGB565-Farbwerte. Auf dem echten Panel hängt die Lesbarkeit zusätzlich vom Einfallswinkel des Lichts und der Blickrichtung ab.

## Betrieb ohne Aufsicht

- Bei „Offline“ fehlt WLAN. „Alt“ kennzeichnet einen fehlgeschlagenen Abruf oder veraltete Daten. Daneben stehen Monat, Tag und Uhrzeit des letzten gültigen Wetterwerts. Nach einem Neustart oder Ortswechsel erscheint bis zum ersten gültigen Abruf „--“.
- Bei gespeicherten Zugangsdaten bleibt die Hauptansicht auch dann verfügbar, wenn der Router später startet. Aura versucht es alle 20 Sekunden erneut und startet nach jeweils 30 Versuchen das WLAN-Modul neu. Bei Rückkehr der Verbindung lädt Aura sofort neue Daten. Nur ohne gespeichertes Netz öffnet sich das Einrichtungsportal. Bei geändertem Passwort das WLAN über die Einstellungen zurücksetzen.
- Für HTTPS benötigt das Gerät nach einem Kaltstart die Uhrzeit über NTP. Bei „NTP ...“ wartet es auf einen Zeitserver und versucht es jede Minute erneut. Für Zürich gelten die lokalen Sommerzeitregeln.
- Bei Abruffehlern wartet Aura zunächst 30 Sekunden, danach 1, 2 und maximal 4 Minuten. Nach sechs aufeinanderfolgenden Transportfehlern trennt das Gerät die WLAN-Verbindung, um DHCP und DNS zu erneuern. Antworten älter als 45 Minuten oder mehr als 5 Minuten in der Zukunft werden abgelehnt.
- Die Netzwerkaufgabe läuft getrennt von der Anzeige. Wenn die Aufgabe oder die Hauptschleife länger als 45 Sekunden blockiert, startet das Gerät neu. Ein regulärer WLAN-Ausfall löst keinen Neustart aus. Der letzte gültige Wetterdatensatz bleibt nur im RAM.

## Bezug zu den offenen Fehlerberichten

Die Änderungen betreffen [Abruffehler](https://github.com/Surrey-Homeware/Aura/issues/44), [ausbleibende Updates](https://github.com/Surrey-Homeware/Aura/issues/43), [Netzausfälle](https://github.com/Surrey-Homeware/Aura/issues/42) und [die Stundenansicht](https://github.com/Surrey-Homeware/Aura/issues/16). Die [Ortssuche](https://github.com/Surrey-Homeware/Aura/issues/41) verwendet eine dynamische Trefferliste und zeigt zur [Unterscheidung gleichnamiger Orte](https://github.com/Surrey-Homeware/Aura/issues/17) Bezirk, Region und Land an, soweit verfügbar. [Nebelsymbole](https://github.com/Surrey-Homeware/Aura/issues/18) werden dunkler dargestellt.

## Build und Test

Im Projektverzeichnis mit PlatformIO ausführen.

```sh
pio run -e cyd
c++ -std=c++17 -I.pio/libdeps/cyd/ArduinoJson/src tests/forecast.cpp -o /tmp/aura-test
/tmp/aura-test < tests/adelboden.json
c++ -std=c++17 tests/recovery.cpp -o /tmp/aura-recovery
/tmp/aura-recovery
```

Der erste Test verwendet eine gespeicherte API-Antwort und prüft auch Frost, echte Nullwerte, fehlende Temperaturen, ungültige Datumsangaben und gekürzte Vorhersagen. Der zweite simuliert Ausfälle, Wiederverbindung und 100.000 Abrufintervalle über mehrere Überläufe des Millisekundenzählers.

Die Konfiguration ist für das ESP32-2432S028R mit ILI9341 und 4 MB Flash ausgelegt. Vor einem Update das Partitionslayout prüfen und ein vollständiges Backup außerhalb von Git ablegen. Es kann WLAN-Zugangsdaten enthalten.

## Guition ESP32-4848S040C

Für das quadratische 4-Zoll-Panel mit ESP32-S3, 16 MB Flash, OPI-PSRAM, ST7701S und GT911 gibt es ein eigenes PlatformIO-Ziel. Ohne Angabe eines Ziels bleibt das CYD voreingestellt.

```sh
pio run -e guition
pio run -e guition -t upload
```

Der zweite Befehl überschreibt die Firmware und schreibt die Partitionstabelle aus `guition.csv`. Vor dem Wechsel von einem anderen Projekt das Gerät sichern und den USB-Port prüfen. Zum Einrichten ohne gespeichertes WLAN mit „Aura“ verbinden.

Die Anzeige startet bei leerem Speicher mit dunkelblauem Verlauf. Oben kurz tippen öffnet die Einstellungen, langes Drücken wechselt zwischen Hell und Dunkel. Ein Tipp in die Vorhersage wechselt zwischen sieben Tagen und sieben Stunden. In den sieben Spalten stehen die Tageshöchstwerte in Weiß und die Tiefstwerte in Hellblau. In der Stundenansicht zeigt die hellblaue Zeile die Niederschlagswahrscheinlichkeit. Die Temperatureinheit steht oben beim aktuellen Wert. Bild und Touch sind gegenüber der nativen Panel-Ausrichtung um 90° nach links gedreht.

Nach dem Flashen die Touch-Zuordnung, Helligkeit und das Aufwecken im Nachtmodus prüfen. Beim Wetterabruf und Speichern der Einstellungen auf Bildversatz achten. Die RGB-Ansteuerung verwendet wie das Garagendisplay zwei interne DMA-Zwischenpuffer.
