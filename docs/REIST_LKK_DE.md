# REIST und LKK auf der CPU

Das optionale Profil ergänzt den [Additionsversuch](PAPER_BENCHMARK_V2_DE.md).
Der zweite Versuch untersucht die Reduktion einzelner vorzeichenbehafteter
Werte. Beide verwenden Moduli von 1 bis INT32_MAX. Alle Befehle sind vom
Projektverzeichnis aus auszuführen. Ergebnisverzeichnisse müssen neu sein.

## Additionsversuch

```sh
python scripts/run_paper_benchmarks.py --lkk --native --affinity-cpu 2 --result-dir build/lkk-full --build-dir build/lkk-native
python scripts/verify_paper_archive.py build/lkk-full
```

Die CPU-Nummer ist an das Testsystem anzupassen. Mit `--wide-only` bleiben
die 126 Fälle mit über die int32-Breite verteilten Eingaben. `--quick`
dient der Funktionsprüfung. Ohne `--lkk` bleibt die bisherige Matrix gültig.

| Methode | Vorbereitung | Addition |
| --- | --- | --- |
| percent | vorzeichenbehaftetes % und Normalisierung | nichtnegatives % |
| bounded | wie percent | höchstens eine Subtraktion |
| centered | wie percent, dann Zentrierung | REIST |
| lkk | LKK des Betrags und Vorzeichenkorrektur | direkte LKK-Reduktion der Summe |
| hybrid | wie lkk, dann Zentrierung | derselbe REIST-Kern wie centered |
| lkk_bounded | wie lkk | derselbe Kern wie bounded |

Das LKK-Profil rechnet bei der Vorbereitung mit int32-Werten. Die
Eingabevektoren der gemeinsamen Erzeugung und das unabhängige Orakel
verwenden int64. Der Betrag von INT32_MIN wird vorzeichenlos berechnet.
Bei fester Bindung kennt der Compiler B auch während der Vorbereitung.
Für Laufzeitmoduli wird der Kehrwert einmal in der Vorbereitung berechnet.
Die reine Kernmessung schließt sie aus. Dort entfallen die beiden letzten
Zeilen mit identischen Kernen. Ein vollständiger Block enthält zwölf
Durchgänge je Methode. Die Rohdaten verwenden Schema 2. Die jeweilige
Methode steht im Feld method. Die Zähler stammen aus dem gemeinsamen
Orakel und sind keine Zählung tatsächlich ausgeführter Maschinenbefehle.

## Direkte Zentrierung und Bereichsauswahl

```sh
cmake -S . -B build/lkk-check -G Ninja -DCMAKE_BUILD_TYPE=Release -DREIST_WARNINGS_AS_ERRORS=ON -DCMAKE_CXX_FLAGS=-march=native
cmake --build build/lkk-check --target bench_centered_lkk centered_lkk_tests bench_paper_addition paper_addition_tests
ctest --test-dir build/lkk-check -R reist.paper --output-on-failure
python scripts/run_centered_lkk.py build/lkk-check/bench_centered_lkk.exe build/lkk-direct-v2
```

Unter Linux entfällt die Endung .exe. Das Programm erbt die CPU-Affinität
der aufrufenden Shell. Für die Messung unter Windows war die Maske des
aufrufenden Prozesses 4, entsprechend dem logischen Prozessor 2.

Die Implementierung in [centered_lkk.hpp](../src/centered_lkk.hpp) verwendet
M = 2^64, A = 2^31, c = ceil(M/B). Mit e = cB − M ist 0 ≤ e < B.
Für −A ≤ T < A und B < A folgt 0 < eT + AB < 2AB < M/2.
Für y = (cT + A) mod M liegt daher yB/M um weniger als eine halbe
Einheit oberhalb des nichtnegativen Rests. Das höchste Bit von y ist
genau dann gesetzt, wenn dieser Rest mindestens ceil(B/2) beträgt.
Das Interpretieren von y als int64 zieht dann M ab. Die vorzeichenbehaftete
obere Hälfte des Produkts mit B liefert unmittelbar den zentrierten Rest.
Bei B = 1 ist c im Maschinenwort null und das Ergebnis ebenfalls null.

Die Kontrollvariante post_center verwendet denselben Versatz und eine
vorzeichenlose obere Produkthälfte mit nachträglicher Zentrierung.
signed_lkk implementiert Satz 2 von
[Lemire, Kaser und Kurz](https://doi.org/10.1002/spe.2689) mit anschließender
Korrektur. shifted verschiebt den Betrag, lkk zentriert nach der
Betragsreduktion. adaptive und adaptive_direct prüfen zuerst, ob null
oder eine Korrektur ausreicht. Nur der Rückfall unterscheidet sich.
static_reist setzt einen garantierten Bereich voraus. Es wird nur für
kanonische Werte und Summen zweier kanonischer Werte zugelassen.

Die Eingaben werden außerhalb der Zeitmessung erzeugt. product16 verwendet
Produkte zweier vorzeichenbehafteter 16-Bit-Zahlen. Für beliebige 64-Bit-
Zwischenprodukte gilt der Beweis nicht. Die Zeiten messen Durchsatz
unabhängiger Werte. In der Zusammenfassung bedeuten Verhältnisse
direct_over_method unter eins einen Vorteil für direct. Der vollständige
Streuungsbereich ist über die Rohdaten zugänglich.
