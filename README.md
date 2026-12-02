# DeepSeek Harness UI

`dsh-ui` ist ein natives Linux-Chatfenster für DeepSeek Harness. SBCL hält den Chat- und Oberflächenzustand; die mitgelieferte `infinity-ui`-Bibliothek rendert über SDL3 GPU. DSH läuft als eigener `dsh --profile sdk`-Prozess. Auf Wunsch lässt sich die UI im laufenden Fenster ändern, ohne den Entwurf oder die Chat-Sitzung zu verlieren.

## Bauen und starten

Voraussetzungen: C17-Compiler, Make, `pkg-config`, SDL3 ≥ 3.2, ein geeigneter GPU-Treiber sowie SBCL mit ASDF und CFFI. CFFI muss über ASDF oder `~/quicklisp/setup.lisp` erreichbar sein. Für den Chat wird eine `dsh`-Installation mit dem SDK-Profil benötigt (getestet mit 0.2.2-rc.5); für den Live-Client und die Test-Fixtures zusätzlich Python 3.

```sh
make -j
bin/dsh-ui
# Nur das native Fenster, ohne DSH-Prozess:
bin/dsh-ui --offline
# DSH in einem anderen Projekt starten:
bin/dsh-ui --cwd /absoluter/pfad/zum/projekt
```

Der Launcher funktioniert auch über seinen absoluten Pfad aus einem anderen Verzeichnis. DSH arbeitet standardmäßig im Verzeichnis, aus dem du die App aufrufst. `--dsh PATH` wählt ein anderes DSH-Binary, `--provider ID` und `--model ID` wählen die SDK-Modellroute (Standard: `deepseek-official` / `deepseek-v4-flash`). Für echte Modellaufrufe muss die Route in DSH konfiguriert sein, etwa in den **Models**-Einstellungen der DSH-Weboberfläche oder über `DEEPSEEK_API_KEY` in der Startumgebung. Die App speichert selbst keine Modellschlüssel.

| Aktion | Bedienung |
| --- | --- |
| Nachricht schreiben und senden | Enter für einen Zeilenumbruch, Ctrl+Enter oder **Send** zum Senden |
| Im Verlauf blättern | Mausrad oder Page Up/Page Down |
| Freigabe erteilen oder ablehnen | Option anklicken oder mit ↑/↓ auswählen und Enter drücken. Es gibt keine vorausgewählte Freigabe. |
| Eine Rückfrage beantworten | Option anklicken oder mit Tab bzw. Alt+↑/↓ zur Auswahl wechseln. Bei Freitext: Ctrl+Enter oder **Answer**. |
| Eine gespeicherte Sitzung fortsetzen | `/resume SESSION-ID` eingeben und senden. Die ID steht in der Statuszeile bei ausreichend breitem Fenster. |

Die Oberfläche zeigt gespeicherte SDK-Ereignisse an, keine Live-Textfragmente. Nach `/resume` hat das Modell seinen bisherigen Kontext; die ältere Nachrichtenliste überträgt das SDK beim Wiederaufnehmen nicht an das Fenster. Neue Ereignisse werden wieder angezeigt. Verwende denselben DSH-Sitzungsspeicher, aus dem die ID stammt.

## Live-Änderungen und Agent-Skill

Standardmäßig lauscht **kein** Socket. Starte die App für eine ausdrücklich gewünschte Live-Entwicklung mit einem neuen, privaten Verzeichnis:

```sh
live_dir=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/dsh-ui-live.XXXXXX")
bin/dsh-ui --live-socket "$live_dir/ui.sock"
```

Der Socket benötigt einen absoluten, druckbaren ASCII-Pfad von höchstens 107 Bytes. Weiche bei Bedarf auf ein privates Verzeichnis unter `/tmp` aus. Der Socket akzeptiert **vertrauenswürdigen Lisp-Code mit den Rechten des Desktop-Benutzers**; nicht weiterleiten und nur für gezielt autorisierte Änderungen aktivieren. Vorhandene Socketeinträge werden nicht überschrieben; beim normalen Schließen entfernt die App ihren eigenen Socket.

Der Projekt-Skill [infinity-ui-live](.agents/skills/infinity-ui-live/SKILL.md) ist in einer neuen DSH-Sitzung mit diesem Projekt als Arbeitsverzeichnis verfügbar. Gib dem Agenten den expliziten Socketpfad und die App-ID `dsh-ui`. Die [Live-Demo](.agents/skills/infinity-ui-live/references/dsh-ui.md) zeigt dieselbe sichtbare Änderung und ihre Rücknahme über die Shell, mit fest an die Zielinstanz gebundenen `status`-, `inspect`- und `eval`-Aufrufen. Für andere Agent-Skills-fähige Programme kann das gesamte Skill-Verzeichnis an deren dokumentierten Installationsort kopiert werden.

## Tests

```sh
make test test-lisp                       # C- und ABI-Tests
make test-dsh                             # SDK, Chat-Zustand und Live-Socket; ohne GPU oder Schlüssel
make test-desktop                         # GPU-Fenster, Fake-SDK, Tool-Freigabe, Live-Demo
make test-desktop-sdk                     # installierter DSH-CLI, lokales Modell-Gateway und Resume
python3 tests/dsh-desktop-smoke.py --mode real-model  # optional, echte Modellroute benötigt Zugang
```

Die Desktop-Tests werden einzeln unter Hyprland ausgeführt. Sie routen nur das eigene Testfenster per PID und ändern keine globalen Regeln. Ein begrenzter GPU-Capture ohne DSH:

```sh
tools/visual/with-routing.sh --class dsh-ui -- bin/dsh-ui --offline --frames 30 --capture /tmp/dsh-ui.png
```

## Arbeitstickets

| Ticket | Ziel |
| --- | --- |
| [tk-8c27f0](.tickets/tk-8c27f0.md) | Native Desktop-App |
| [tk-97180c](.tickets/tk-97180c.md) | SDK-Anbindung |
| [tk-16312d](.tickets/tk-16312d.md) | Interaktiver Chat |
| [tk-b30e19](.tickets/tk-b30e19.md) | Lokaler SBCL-Live-Zugriff und CLI |
| [tk-419cb1](.tickets/tk-419cb1.md) | Portabler Agent-Skill für Live-Änderungen |

`agenticket list` zeigt den jeweiligen Bearbeitungsstand.

## Übernommene Basis

Die Grafikbibliothek stammt aus `infinity-ui`, Revision `1a3e85a`. Die [ursprüngliche Dokumentation](INFINITY-UI.md) enthält Build-Anweisungen für Submodule, Bibliotheks-API und Beispiele. Das [Live-Lisp-Beispiel](examples/lisp/live-demo.lisp) zeigt den übernommenen Frame-Loop. [Lizenz](LICENSE) und [Drittanbieterhinweise](THIRD_PARTY.md) gelten für die übernommenen Bestandteile.
