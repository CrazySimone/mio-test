# Countdown Timer – sorgente FFGL per Resolume Arena

Countdown **HH:MM:SS** come sorgente visiva (si trascina in una clip come qualsiasi generatore),
con font, durata, colore di sfondo e lampeggio di fine corsa configurabili.

## Stato reale del progetto (leggere prima)

| Parte | Stato |
|---|---|
| Logica del countdown (parsing durata, formato, soglia, fasi di lampeggio, arresto a zero) | **Compilata e testata** (`tests/test_core.cpp`, con AddressSanitizer/UBSan) |
| Lettura del nome interno di un font TTF/OTF | **Testata** su un TTF reale |
| Codice plugin FFGL + rasterizzatore GDI | Scritto sulle API dell'SDK Resolume (letto dal repo ufficiale), controllo sintattico su stub. **Non ancora compilato né caricato in Resolume** |
| DLL compilata | **Non inclusa**: va generata con la build qui sotto (la CI GitHub la produce da sola) |

La prima compilazione contro l'SDK reale potrebbe richiedere piccoli aggiustamenti di firma/include.
La CI fallisce in modo esplicito se la DLL non esporta `plugMain`.

## Architettura

* **Formato**: plugin **FFGL 2.x** (DLL x64), tipo `FF_SOURCE`. È il formato nativo di Resolume 7+
  (SDK: https://github.com/resolume/ffgl, plugin compilati con master funzionano da Resolume 7.3.1).
* **Rendering**: Resolume usa un contesto OpenGL *core profile*. Il testo è rasterizzato con **GDI**
  (font installati e file TTF/OTF, via `AddFontResourceEx` privato) in una maschera 8 bit, **solo quando cambia
  il secondo**; ogni frame è un solo triangolo a schermo intero con shader `#version 410 core`.
  Le cifre stanno in celle a larghezza fissa: niente "ballonzolamento" orizzontale.
* **Nessun software esterno**: runtime statico (`/MT`) e GLEW statico, niente DLL aggiuntive.
* Solo Windows x64. Per macOS servirebbe un rasterizzatore CoreText (non incluso).

## Struttura

```
CMakeLists.txt
src/CountdownCore.h        logica pura (tempo, formato, blink)
src/FontName.h             lettura tabella 'name' di TTF/OTF
src/TextRasterizerWin.*    rasterizzazione testo GDI
src/CountdownPlugin.cpp    plugin FFGL (parametri, shader, rendering)
tests/test_core.cpp        test della logica
.github/workflows/build.yml  CI: test + DLL Windows come artefatto
scripts/build_windows.ps1  build locale
```

## Compilazione

**Opzione A – GitHub (nessuna installazione):** carica la cartella in un repository, apri *Actions → build*
(o fai un push). Scarica l'artefatto `CountdownTimer-win64` → `CountdownTimer.dll`.

**Opzione B – locale:** Visual Studio 2022 (carico di lavoro C++), CMake, git; poi in PowerShell dalla radice:

```powershell
.\scripts\build_windows.ps1
```

Lo script installa GLEW statico con vcpkg, compila in Release e copia la DLL in Extra Effects se la cartella esiste.
Per build riproducibili fissa `-DFFGL_GIT_TAG=<commit>` (di default segue `master`).

## Installazione

1. Chiudi Resolume.
2. Copia `CountdownTimer.dll` in `Documenti\Resolume Arena\Extra Effects\`.
3. Avvia Resolume (i plugin vengono letti solo all'avvio). Il plugin appare tra le sorgenti FFGL come **Countdown Timer**.

## Parametri

| Parametro | Funzione |
|---|---|
| **Font** | Menu dei font installati (default Arial). |
| **Font File** | Percorso di un `.ttf`/`.otf` (es. `C:\Fonts\Digital.ttf`). Se valido ha la precedenza sul menu; se vuoto o non valido si usa il menu. |
| **Duration** | `HH:MM:SS`; accetta anche `MM:SS` o `SS` (`90:00` = 90 minuti). Massimo 99:59:59. Default `00:10:00`. |
| **Background Color** | Selettore colore dello sfondo. |
| **Blink Mode** | `OFF` / `BACKGROUND` / `TIMER` / `BOTH`. |
| **Blink Color** | Colore alternato allo sfondo normale (modi BACKGROUND e BOTH). |
| **Blink Threshold** | Stesso formato di Duration. Il lampeggio parte quando il tempo mostrato è ≤ soglia (es. `00:01:00` → a 01:00). `0` = lampeggio disattivato. |
| **Restart** | Pulsante: riporta il countdown alla durata impostata. Unico extra, necessario per poter ripartire (mappabile a MIDI/OSC/tastiera). |

## Comportamento

* Parte dalla durata impostata al **primo frame renderizzato** dell'istanza; cambiare **Duration** o premere **Restart** lo riavvia.
* Arriva a `00:00:00` e si ferma (mai negativo).
* Lampeggio: periodo 1 s, agganciato al cambio delle cifre (prima metà normale, seconda metà "allarme").
  BACKGROUND alterna sfondo/Blink Color; TIMER alterna cifre visibili/invisibili; BOTH fa entrambe in sincrono.
  Dopo lo zero il lampeggio **continua** (segnala la scadenza) finché non si preme Restart o si cambia Duration.
* Il colore delle cifre non è un parametro: nero o bianco, scelto automaticamente per contrasto con lo sfondo mostrato.
* Il testo occupa ~90% della larghezza, centrato; si adatta a qualsiasi risoluzione.

## Da verificare al primo test in Resolume

1. Il plugin compare e si carica (altrimenti guarda il log di Resolume e l'esito di `dumpbin /exports`).
2. **Quando parte il conteggio**: dipende da quando Resolume crea l'istanza della clip. Se alla ritrigger della clip non riparte, usa **Restart**.
3. I menu (Font, Blink Mode) ricevono il valore corretto, e i due selettori colore compaiono come tali.
4. Orientamento dell'immagine (testo dritto) e assenza di artefatti in altri compositor/risoluzioni.
5. Il campo Font File accetta il percorso incollato (eventuali virgolette vengono rimosse).

## Limiti noti

* Il selettore file nativo (FF_TYPE_FILE) non è usato: il file font si indica con un percorso testuale.
* Elenco dei font fissato quando il plugin viene istanziato; un font installato a Resolume aperto richiede un riavvio.
* Solo Windows; niente macOS.
