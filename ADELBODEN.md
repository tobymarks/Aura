# Aura für Adelboden

Das Display zeigt Modellwerte von Open-Meteo für die Außenluft in zwei Metern Höhe. Die Ortsmitte von Adelboden (46.49142, 7.56031, rund 1328 m) ist der Standard bei leerem Speicher. Gespeicherte Einstellungen haben Vorrang. Bei einer Wohnung am Hang können Höhe, Sonneneinstrahlung und Kaltluft im Tal zu Abweichungen führen.

Die große Zahl zeigt Zehntelgrade. „Stand“ gibt die Ortszeit des Wetterwerts an. „Jetzt“ rundet denselben Wert auf ganze Grad. Die weiteren Stunden zeigen die Prognose. Fehlen Temperaturdaten oder schlägt der Abruf fehl, blendet Aura die Werte aus und versucht es nach einer Minute erneut. Im Normalbetrieb erfolgt der Abruf alle zehn Minuten.

## Build und Test

Im Projektverzeichnis mit PlatformIO ausführen.

```sh
pio run -e cyd
c++ -std=c++17 -I.pio/libdeps/cyd/ArduinoJson/src tests/forecast.cpp -o /tmp/aura-test
/tmp/aura-test < tests/adelboden.json
```

Der Test verwendet eine gespeicherte API-Antwort und prüft auch Frost, echte Nullwerte, fehlende Temperaturen, ungültige Datumsangaben und gekürzte Vorhersagen.

Die Konfiguration ist für das ESP32-2432S028R mit ILI9341 und 4 MB Flash ausgelegt. Vor einem Update das Partitionslayout prüfen und ein vollständiges Backup außerhalb von Git ablegen. Es kann WLAN-Zugangsdaten enthalten.
