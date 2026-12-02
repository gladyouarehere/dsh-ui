 Gesamtfazit
  Kurzfassung: Astra + GLM haben ein überraschend starkes, technisch
  sehr diszipliniertes Ergebnis abgeliefert. Alle 14 Tickets in
  .tickets/ sind echt umgesetzt (keine stillen Stubs), plus zwei
  zusätzliche Meilensteine (Find in Files und Agent Fleet / VPS-
  Handoff). Der C17-/CFFI-Stack, die Speicherverwaltung, die Frame-
  Performance (0 steady-state Allokationen) und die Optik liegen auf
  hohem Niveau.
  Aber: Zwei Dinge sind kritisch, bevor du es im Alltag oder heute
  Nacht auf einem VPS einsetzt:
  1. Im Agent-Fleet-/VPS-Teil stecken 4 echte Praxis-Blocker, die die
  synthetischen Tests nicht erwischt haben (u. a. scheitert Hand off
  chat bei jedem lokalen Chat, der je bash benutzt hat, und bei
  Standard-Ubuntu/Debian-umask 0002-Klonen).
  2. Im Desktop-UI & PTY gibt es ~8 echte Alltags-Bugs (z. B.
  abgeschnittener Previ...-Button, Ctrl+W im Terminal schließt
  Workspace-Tabs, kein Tastatur-Scrollen im Markdown-Preview).
  3. Alles (~13.000 Zeilen seit a57827e) liegt noch komplett
  uncommitted im Working Tree.
  ──────
  1. Verifikation: Build, Tests & Live-Screenshots
  Alles lokal frisch gebaut und komplett durchlaufen lassen — 100 %
  grün:
  • Build & C/CFFI: make clean && make -j (0 Warnings unter -std=c17 -
  Wall -Wextra -Wpedantic), make test (26 ASan/UBSan-Tests inkl. Zero-
  Alloc-Wrapper), make test-lisp (156/156 C-Funktionen & Struct-Layouts
  exakt synchron auf ABI 9).
  • Headless Lisp & Fleet: make test-dsh (SDK, Live-Socket, 11
  Workspace-Suites, Real-PTY, 0-Byte-Allocation-Nachweise), make test-
  fleet (17 Python-Tests).
  • GPU, echtes SDK, echtes SSH & Pixel-Goldens: make test-desktop,
  make test-desktop-sdk (dsh 0.2.2-rc.5 + lokales Gateway), make test-
  fleet-ssh (echtes Loopback-OpenSSH), make test-desktop-visual (10/10
  Desktop-Goldens), tools/visual/regress.sh (14/14 Gallery-Goldens).
  • Live-Inspektion auf dem echten dsh-ui-Repo:
      • Alle 10 Goldens in tools/visual/dsh-golden/ geprüft, plus 6
      frische Live-Captures erzeugt (im Scratch-Ordner):
	  •
          ~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b
          782107d/scratch/live-real-1280.png &
          ~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b
          782107d/scratch/live-real-compact.png (Responsive-Verhalten
	  bei 760×560 klappt sehr gut: Suchbutton wird zum Icon,
	  Modellname kürzt sich sauber).
	  •
          ~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b
          782107d/scratch/live-readme-split.png (Markdown-Preview sehr
	  scharf — deckte direkt den Previ...-Bug auf).
	  •
          ~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b
          782107d/scratch/live-real-search.png (echte Suche nach
	  ns_textarea_content_height über 271 Dateien: extrem sauber &
	  schnell).
          •
          ~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b
          782107d/scratch/live-real-terminal.png (echter Bash-Prompt im
	  Drawer) &
          ~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b
          782107d/scratch/gallery-textarea.png (Soft-Wrap, UTF-8/Emoji,
	  Undo, Horizontal-Follow).
  ──────
  2. Gefundene Bugs & Risiken (priorisiert)
  A. Blocker für echten VPS-/Agent-Fleet-Einsatz
  1. Jeder Chat, der bash ausgeführt hat, scheitert bei Hand off chat —
  tools/fleet/checkpoint.py:458-464
      • Die installierte dsh 0.2.2-rc.5 schreibt bei jedem normalen
      bash-Aufruf job/registered und job/settled ins Session-Log. Beide
      Events fehlen in _EVENTS (und web_search/skill fehlen in _TOOLS).
      Die Tests merkten es nicht, weil sie nie ein echtes bash-Tool auf
      der Quelle ausgeführt haben.
  2. Standard-Linux-Klone (umask 0002 oder unterschiedliche Umasks)
  brechen Checkpoint-Verifikation — tools/fleet/checkpoint.py:131-139,
  tools/fleet/checkpoint.py:434-435
      • _owned()/_trust_dir() lehnen gruppenbeschreibbare Dateien
      (0o022) ab — auf Ubuntu/Debian/Fedora (umask 0002) erzeugt git
      clone aber 0775/0664. Zudem hasht _snapshot() das komplette
      st_mode statt Dateityp + Git-Executable-Bit (0o111), sodass 0600
      (Laptop) vs 0644 (VPS) trotz identischer Dateien abgelehnt wird.
  3. Erster fehlgeschlagener Handoff blockiert die Session-ID dauerhaft
  auf dem VPS — tools/fleet/runner.py:691-715
      • restore_checkpoint() publiziert das Session-Verzeichnis
      irreversibel, bevor dsh gestartet und initialize geprüft wird.
      Fehlt z. B. beim ersten Versuch dsh im PATH oder der API-Key,
      schlägt jeder spätere Retry dauerhaft mit Destination session
      already exists fehl.
  4. 6-Sekunden-Polling-Busy-Lock bei langsamem/unerreichbarem Host —
  app/fleet.lisp:63-71, app/fleet.lisp:279-298
      • next-poll wird vor dem SSH-Start auf now + 6s gesetzt. Dauert
      ein Host ≥ 6 s (z. B. ConnectTimeout=6), startet nach Abschluss
      im selben Frame sofort der nächste Refresh. Dadurch bleibt busy =
      T und andere Aktionen (Add host, Start agent, Reply, Stop) werden
      verworfen (inkl. eingetipptem Text).
  5. Weitere Fleet-Bugs:
      • Zwei SSH-Aliase auf demselben VPS duplizieren alle Jobs
      (tools/fleet/runner.py:347, widerspricht docs/vps.md:30), weil
      list die user-weite SQLite-DB nicht nach Projektpfad filtert.
      • Remote-Tab dupliziert Antworten bei Tab-Wechsel
      (app/fleet.lisp:107-113), weil list auf 1.024 Bytes kürzt und
      status bis 12.000 Zeichen liefert → String-Ungleichheit fügt
      denselben Output erneut an.
      • SSH-Härtung: -oForwardX11=no -oControlMaster=no -
      oControlPath=none fehlen in tools/fleet/controller.py:103-104
      (ClearAllForwardings=yes deaktiviert kein ForwardX11, und ein
      bestehender ControlMaster kann -oForwardAgent=no umgehen).
      • Fehlende Verwaltung: Kein Remove host (bei 8-Host-Limit ist ein
      Tippfehler dauerhaft und triggert den 6s-Busy-Lock), kein Resume
      für gestoppte/errored Remote-Jobs (obwohl runner.py es schon
      kann), und dispose-fleet (app/fleet.lisp:51-54) joint den Fleet-
      Worker-Thread nicht.
  B. Echte Alltags-Bugs in UI, C-Widgets & PTY
  1. Preview-Button in der Tab-Leiste immer zu Previ... abgeschnitten —
  app/tabs.lisp:395-402, app/tabs.lisp:497-498
      • Live in live-readme-split.png gesehen: Dem Preview-Segment
      fehlen rechnerisch ~0,05 em (~0,65 px), sodass es bei jeder
      Fensterbreite gekürzt wird.
  2. Ctrl+W im Terminal schließt Workspace-Tabs statt Bash-Wort zu
  löschen — app/tabs.lisp:530-531
      • Die Tab-Leiste nimmt nur +pane-composer+ aus, nicht +pane-
      terminal+. Ebenso schluckt app/overlays.lisp:367 Ctrl+Q auch im
      Terminal.
  3. Markdown-:preview hat kein Tastatur-Scrollen —
  app/viewer.lisp:785-790
      • Up/Down/PageUp/PageDown/Home/End reagieren in der Markdown-
      Vorschau gar nicht (nur Mausrad), und es gibt keine Scrollbar.
  4. Modal-Öffnen während Drag klemmt Selektion fest —
  app/view.lisp:216-224
      • Öffnet man z. B. Alt+X / Ctrl+Shift+F während gedrückter
      Maustaste im Composer oder CodeView, bleiben ns_textarea.
      selecting / ns_codeview.selecting gesetzt; nach Schließen des
      Modals selektiert bloße Mausbewegung weiter.
  5. PTY-Teardown: fehlendes SIGHUP + 150 ms Zwangsschlaf —
  tools/dsh-pty.c:139-154
      • Interaktive Shells (-i) ignorieren SIGTERM; wenn ein
      Foreground-Job eine eigene pgrp hat, bekommt die Shell-pgrp (-
      pid) auch durch close(master) kein SIGHUP. Außerdem schläft
      dsh_pty_stop immer volle 150 ms statt waitpid/waitid(WNOHANG) zu
      pollen, und es fehlt ein pid <= 1-Guard.
      • Zusätzlich leitet app/terminal-runtime.lisp:101-107
      LINES/COLUMNS/INFINITY_UI_LIBRARY/DSH_UI_PTY_LIBRARY in die User-
      Shell weiter.
  6. Eingeklappte/inaktive Terminal-Tabs leeren ihren 64-KiB-Ringpuffer
  nicht — app/terminal.lisp:605-613
      • terminal-tab-receive läuft nur beim Zeichnen des aktiven,
      sichtbaren Terminals; Hintergrund-Builds über 64 KiB verlieren
      Ausgabe und setzen SGR-Farben zurück.
  7. Explorer-Footer kollidiert mit Agents-Button & inotify-
  Endlosschleife — app/explorer.lisp:1138-1141,
  app/explorer.lisp:348-383
      • Lange Footer-Texte (find: ... (no match)) laufen unter den
      fixen 88-px-Agents-Button. Und wenn inotify_add_watch fehlschlägt
      (z. B. Watch-Limit ENOSPC), triggert die Scanner-Loop alle 500 ms
      ungebremst einen vollen Rescan.
  8. Hover-Focus-Follows-Mouse bricht Explorer Type-to-Find —
  app/layout.lisp:65-70, src/focus.c:82-89
      • Weil text_entry für Explorer 0 ist, stiehlt leichtes Maus-
      Wackeln aus der Sidebar sofort den Fokus und löscht eine laufende
      Type-to-Find-Suche.
  9. Weitere kleine Funktionsbugs:
      • Tab-Breiten-Cache (app/tabs.lisp:362-383): Bei Übergang eines
      Chats auf :remote (Label "Chat" → Hostname) wird die Tab-Breite
      erst nach Resize/Tab-Wechsel neu berechnet.
      • Markdown-Syntax-Highlighting (src/widgets/markdown.c:254-260):
      Unbalancierte ' färben in Common Lisp ('symbol) und Rust (<'a>)
      den Rest der Zeile grün.
      • Find in Files (app/content-search.lisp:120,
      app/search-panel.lisp:109-112): sb-posix:read wiederholt nicht
      bei EINTR, und in jedem Git-Repo mit Dotfiles (.gitignore, .
      tickets/) meldet eine 0-Treffer-Suche immer :partial statt :no-
      match.
      • Text-Input-Modal (app/overlays.lisp:517-531): Nutzt
      hartcodierte RGB-Werte statt Theme-Tokens (ignoriert Live-
      Theming) und hat keinen IME-Guard für Enter.
      • start.sh (start.sh:28-30): Bricht unter set -eu hart ab, wenn
      dsh.service auf einem System nicht existiert.
  C. Visueller Feinschliff & Repo-Hygiene
  • Shortcut-Konsistenz: Sidebar/Terminal/Palette-Prompt nutzen Emacs-
  Stil (M-e, M-m, M-x), während Launchpad & Palette-Zeilen Alt+E, Alt+M,
  Alt+Q, Alt+X anzeigen — einheitlich auf Alt+… (oder M-…) wirkt
  ruhiger.
  • Approval-Optionskarten (tools/visual/dsh-golden/approval.png): In
  den Optionen ist Titel (Deny) sehr nah an der Beschreibung (Reject
  this tool call.); 2–3 px mehr Innenabstand machen es deutlich
  luftiger.
  • Statusbar-Workspace-Chip (tools/visual/dsh-golden/shell-empty.png):
  Der Chip um den Projektnamen (dsh-ui/workspace) hat kaum Kontrast
  gegen #181B22 und kaum Abstand zum Statustext davor.
  • Explorer-Scrollbar: Bei >25 Einträgen
  (~/.gemini/antigravity-cli/brain/88733cf5-1360-4166-99a0-4ac6b782107d
  /scratch/live-real-1280.png) ist kein Scrollbar-Indikator sichtbar,
  sodass abgeschnittene Dateien unten nicht offensichtlich scrollbar
  wirken.
  • Git-Hygiene: Alles liegt noch uncommitted auf main; dabei sind auch
  tests/__pycache__/ (untracked) und viele neue Dateien mit 0600-
  Rechten (statt 0644) entstanden.
  ──────
  Wie sollen wir weitermachen?

  Wenn du willst, kann ich direkt eins (oder beides) davon übernehmen:

  1. Quick-Win-Fix-Paket für Desktop-UI & PTY (Preview-Button, Ctrl+W
  im Terminal, Markdown-Tastatur-Scrollen, Modal-Drag-Reset, Explorer-
  Footer/Agents-Überlappung, dsh-pty.c SIGHUP + schnelles Polling,
  markdown.c Lisp/Rust-', Find in Files EINTR/:partial, Text-Input-
  Theme) + visuelle Goldens prüfen.
  2. VPS-/Fleet-Härtungspaket (bash job/registered-Events, umask
  0002/Mode-Hash-Fix, restore_checkpoint erst nach dsh-Handshake, 6s-
  Polling-Fix, Remote-Output-Duplikation, Multi-Alias-Filterung, SSH
  ForwardX11=no/ControlMaster=no, Remove host + docs/vps.md-Update).
  3. Danach aufräumen (__pycache__, Dateirechte) und sauber in logische
  Commits aufteilen (oder offene Punkte als agenticket-Tickets
  festhalten).
