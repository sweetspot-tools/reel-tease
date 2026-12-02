# Reel Tease — Cassette planner e playback deck

Data: 2026-12-01
Stato: approvato. Repository: `sweetspot-tools/reel-tease`.

## 1. Intento

Creare un'applicazione desktop standalone multipiattaforma che aiuti a preparare e riprodurre musica verso un registratore a cassette. L'app importa file audio, suggerisce diverse disposizioni per i lati A e B, consente correzioni manuali stabili, genera le pause realmente durante il playback e instrada l'audio verso dispositivo e canali scelti. Offre inoltre metering, trim non distruttivo, una preparazione essenziale e trasparente del programma e un assistente per autocalibrare la catena interfaccia audio–registratore–cassetta con il minimo intervento possibile.

L'app serve a evitare calcoli manuali e tentativi sprecati senza togliere all'utente il controllo sull'ordine musicale.

## 2. Criteri di riuscita

- Tutte le tracce che possono entrare nella cassetta sono collocate senza tagliarle.
- L'utente riceve più proposte comprensibili, non una singola soluzione opaca.
- Tracce e pause possono essere spostate/modificate senza blocchi dell'interfaccia.
- Un lato viene riprodotto senza interruzioni accidentali, con i silenzi stabiliti dall'app.
- Dispositivo e canali di uscita sono espliciti e persistenti, senza affidarsi all'uscita predefinita del sistema.
- Meter, gain e analisi sono abbastanza accurati per preparare un riversamento; le raccomandazioni analogiche non vengono presentate come certezze senza una calibrazione reale.
- La preparazione automatica preserva i rapporti musicali fra le tracce e dichiara ogni elaborazione applicata.
- Dopo una calibrazione completa, un controllo rapido identifica collegamenti, gain o routing cambiati prima di sprecare un lato.
- La stessa base compila e viene verificata su Linux, Windows e macOS.

## 3. Obiettivi

- Importare file audio comuni e leggerne durata e metadati.
- Gestire cassette standard C30, C46, C60, C74, C90, C100 e C120, più durata personalizzata.
- Consentire durate reali e differenti per lato A e B.
- Configurare silenzio iniziale e finale di ciascun lato.
- Configurare una pausa distinta per ogni transizione fra tracce.
- Produrre suggerimenti secondo più strategie:
  - conservare l'ordine e scegliere il miglior cambio lato;
  - bilanciare i lati;
  - riempire il lato A il più possibile;
  - riordinare liberamente per ridurre lo spazio inutilizzato.
- Presentare più candidati quando soluzioni quasi equivalenti hanno ordini differenti.
- Permettere drag-and-drop nello stesso lato e tra i lati, più comandi accessibili su/giù/sposta lato.
- Riprodurre un lato completo o soltanto una transizione, composta da coda della traccia, pausa e inizio della successiva.
- Navigare tra transizioni con precedente/successiva.
- Esportare playlist M3U8 per lato.
- Salvare e riaprire un progetto completo.
- Selezionare dispositivi audio, ingressi/uscite e canali.
- Misurare picco, RMS e LUFS; offrire gain e Trim non distruttivi.
- Analizzare tutte le tracce e prepararle con un unico comando per la catena realmente calibrata, lasciando disponibili anteprima, override e controlli individuali.
- Calibrare registratori a due o tre testine mediante segnale inviato e ritorno acquisito.
- Gestire preset modificabili per interfaccia audio, registratore/outboard e cassetta.
- Mantenere il funzionamento completamente manuale con qualunque registratore e predisporre un controllo transport aperto, opzionale e basato sulle capacità dichiarate dall'hardware.

## 4. Non obiettivi iniziali

- Non è una DAW e non offre editing della forma d'onda, montaggio o mastering creativo completo; la minisuite serve solo a rendere materiale stereo già finito o quasi finito adatto al riversamento.
- Non modifica i file audio originali.
- Non spezza una traccia tra due lati.
- Non controlla fisicamente bias, livello, azimuth o Dolby; guida l'utente nelle regolazioni. Il transport resta manuale quando non è disponibile un driver Deck Control compatibile.
- Non promette un livello di registrazione ideale basandosi soltanto sul tipo di cassetta.
- Non implementa codifica o decodifica Dolby: Dolby è metadato del preset e parte delle istruzioni di calibrazione del deck.
- Non nasce come plugin; la prima forma è una app standalone. Un plugin futuro non deve condizionare la prima architettura oltre alla separazione del motore.
- Non incorpora né traduce codice dal progetto Python `tape-organizer`.

## 5. Anti-obiettivi

- UI decorativa che nasconde durate, sforamenti o routing.
- Ottimizzazione che cambia ordine senza dichiararlo.
- Audio affidato a un motore web o al dispositivo predefinito implicito.
- Operazioni di analisi o file I/O nel thread audio realtime.
- Normalizzazione distruttiva o limiter/compressione applicati di nascosto.
- Uniformare tutte le tracce a un unico valore LUFS annullando differenze musicali intenzionali.
- Preset hardware presentati come sostituti della misura della catena reale.

## 6. Vincoli e direzione tecnica

- Open source sotto AGPL-3.0.
- Nome prodotto: **Reel Tease**; slug repository ed eseguibile: `reel-tease`; bundle id: `com.sweetspot-tools.reeltease`.
- C++20, CMake e JUCE 8 fissato come submodule, seguendo le convenzioni di `sweetspot-tools/swingers`.
- Applicazione nativa JUCE su Linux, Windows e macOS.
- Backend audio nativo JUCE; niente Tauri, Electron o Python nel prodotto.
- Build e test multipiattaforma tramite GitHub Actions.
- Backend richiesti nella prima release multipiattaforma: WASAPI e ASIO su Windows; ALSA, JACK e PipeWire su Linux; Core Audio su macOS. Configurazione, packaging e test devono dichiarare chiaramente la disponibilità effettiva di ciascun backend.
- Codice nuovo e indipendente. Il semplice progetto Python discusso in fase esplorativa non è dipendenza né fonte incorporata.
- Componenti riutilizzabili interni a Sweetspot Tools possono essere adottati solo dopo verifica di licenze e confini; il loudness meter BS.1770-4 di Happy Ending è il primo candidato.
- Il controllo hardware non è vincolato a un marchio: protocollo, API, driver di riferimento, firmware e progetto dell'eventuale adattatore devono essere aperti e documentati.

## 7. Approcci considerati

### Tecnologia

1. **JUCE/C++ nativo — scelto.** Offre audio device management, GUI, file playback, CMake e distribuzione multipiattaforma; è già presente nell'organizzazione e l'AGPL è compatibile con il progetto open source.
2. **Rust nativo.** Buona portabilità e binari compatti, ma richiederebbe più lavoro per costruire un'esperienza audio completa già disponibile in JUCE.
3. **Tauri + motore Rust.** UI rapida da sviluppare, ma separa due runtime e aumenta la complessità intorno al thread realtime e al routing.

### Linguaggio visivo

1. **Fairy Tapes adattato a desktop — scelto.** Riusa il sistema grafico interno della suite e lo applica a liste dense, routing, meter e calibrazione senza trasformare l'app in un plugin sovradimensionato.
2. **Rack tecnico ispirato a Swingers.** Resta un buon riferimento strutturale per densità e disposizione, ma da solo non dà a Reel Tease l'identità desiderata.
3. **Utility minimale.** Efficiente ma non riconoscibile come prodotto Sweetspot Tools.

La direzione scelta usa fedelmente il linguaggio Fairy Tapes — pannello nero materico, serigrafia chiara, ambra, meter a LED, etichette di carta, controlli rack, viti e usura — con la geometria funzionale di una applicazione desktop. La cassetta animata e il transport da registratore sono elementi informativi e operativi centrali; proporzioni e disposizione esatte restano da affinare con un mockup fedele al kit condiviso.

## 8. Architettura concettuale

### `core/`

Modello di progetto, tracce, lati, pause, durate, preset e algoritmi di disposizione. Nessuna dipendenza dalla GUI e nessun accesso al dispositivo audio. Gli algoritmi ricevono dati immutabili e restituiscono candidati con punteggi e spiegazioni.

### `audio/`

Decodifica e ricampionamento, playlist realtime, generatore di silenzio, preview delle transizioni, routing di canale, gain, preparazione DSP non distruttiva, meter, acquisizione del ritorno e segnali di calibrazione. Comunicazione lock-free o con snapshot atomici verso la GUI; niente allocazioni o I/O non deterministico nel callback audio.

### `analysis/`

Analisi offline di picco, RMS, LUFS e metadati; cache invalidabile in base a identità e modifica del file. Calcolo del Trim e analisi dei test registrati. Le operazioni lunghe sono cancellabili e non bloccano la UI.

### `ui/`

Finestra JUCE ridimensionabile, pannelli dei lati A/B, transport, meter, routing, editor dei preset e assistente di calibrazione. Le liste usano un modello virtualizzato affinché il drag resti fluido anche con molte tracce.

### `persistence/`

Formato di progetto versionato, leggibile e validato; preset globali dell'utente separati dalle copie incorporate nel progetto. Salvataggio atomico e nessuna sovrascrittura di dati illeggibili.

### `deck_control/`

API transport indipendente dal modello, workflow capability-based e fallback manuale. Un driver MIDI generico comunica con adattatori class-compliant; bridge esterni isolati coprono protocolli che non possono usare MIDI. Nessun driver hardware entra nel callback audio e un suo errore non deve interrompere o corrompere il motore realtime.

## 9. Modello dei dati

- **Track:** id stabile nel progetto, percorso, metadati, durata, risultati analisi, gain, stato collegato/sganciato, classificazione di preparazione e parametri DSP non distruttivi.
- **Transition:** id della traccia precedente e successiva, durata del silenzio, durata della coda e dell'intro per la preview.
- **TapeSide:** tracce ordinate, silenzio iniziale, silenzio finale, capacità effettiva.
- **CassetteProject:** lati, tracce non collocate, strategia corrente, candidati, routing, preset incorporati e impostazioni di playback.
- **LinkedTrimGroup:** gruppo predefinito comprendente tutte le tracce; una traccia sganciata mantiene il gain corrente e diventa indipendente. L'architettura non impedisce più gruppi futuri, ma la prima UI presenta un solo gruppo principale e tracce individuali.
- **AudioInterfacePreset:** dispositivo/logica di corrispondenza, canali, livello nominale e calibrazione dBFS↔analogico.
- **DeckPreset:** marca/modello, ingressi/uscite, riferimento del meter, tipi di nastro, Dolby, due/tre testine, note e risultati misurati.
- **CassettePreset:** marca/modello, tipo I/II/IV, durata nominale/reale, bias e dati tecnici documentati, più risultati specifici della misura.
- **DeckControlProfile:** driver e dispositivo scelti, identità verificata, capacità dichiarate, mapping del deck e impostazioni non sensibili; nessun comando viene considerato disponibile solo in base al nome del modello.

La pausa appartiene alla traccia precedente ed è presentata come “pausa dopo questa traccia”. Quando la traccia viene spostata, la sua pausa la segue. La traccia finale di un lato conserva il valore ma la pausa inter-traccia non viene riprodotta né conteggiata finché non torna ad avere una traccia successiva; il post-roll del lato resta una proprietà separata. L'interfaccia evidenzia il risultato durante il drag.

## 10. Disposizione e punteggio

- Ogni candidato deve rispettare capacità del lato includendo pre-roll, pause e post-roll.
- La soluzione è un problema di partizionamento/ordinamento; non si usa soltanto greedy longest-first.
- Per quantità normali di tracce si cerca una soluzione esatta o dimostrabilmente ottima entro limiti pratici; per insiemi grandi si può usare una ricerca limitata con indicazione esplicita che il risultato è il migliore trovato.
- Il punteggio è multidimensionale, non una media nascosta: spazio residuo A/B, differenza tra lati, numero di spostamenti rispetto all'ordine originale e rispetto dei vincoli dell'utente.
- L'utente sceglie la strategia e vede perché un candidato è proposto.
- Dopo modifiche manuali l'app non riottimizza automaticamente e non distrugge il lavoro; genera nuove proposte soltanto su comando.

## 11. Playback e routing

- Apertura esplicita del dispositivo con selezione di sample rate, buffer e canali fisici.
- Uscita stereo mappabile su qualunque coppia disponibile; ingresso di ritorno mappabile separatamente.
- Il dispositivo resta aperto durante un lato; le tracce vengono preparate in anticipo e concatenate senza gap accidentali.
- Il silenzio tra le tracce è generato dal motore per la durata configurata.
- Un lato riproduce: silenzio iniziale → tracce e pause → silenzio finale → stop automatico.
- La preview di transizione riproduce: ultimi N secondi → pausa reale → primi N secondi; N è configurabile.
- Prev/Next navigano tra transizioni senza cambiare l'ordine.
- Il routing del ritorno non viene mai monitorato direttamente sull'uscita durante la calibrazione, per evitare feedback.
- Errori di device removal, formato o underrun interrompono in sicurezza e producono un messaggio utile; non si cambia automaticamente dispositivo durante una registrazione.

### Deck Control aperto e opzionale

- Reel Tease funziona sempre con un **Manual Deck**: transport, countdown e assistente indicano le azioni fisiche senza fingere che siano state eseguite.
- La Deck Control API usa capacità atomiche, fra cui Play avanti/indietro, Stop, Pause, Record, Rewind, Fast Forward, selezione deck, lettura stato e lettura contatore. Ogni dispositivo dichiara soltanto quelle realmente implementate.
- L'automazione può essere parziale. Il workflow esegue i comandi disponibili e inserisce istruzioni/conferme manuali per gli altri; non richiede un supporto tutto-o-niente.
- Il primo trasporto consigliato è **USB MIDI class-compliant**, disponibile senza driver proprietari sui tre sistemi supportati. Un protocollo SysEx aperto e versionato gestisce identificazione, capability negotiation, comandi, acknowledgement, stato ed errori.
- MIDI Learn per controller dell'interfaccia e MIDI Deck Control sono funzioni distinte: il primo controlla Reel Tease, il secondo controlla un adattatore del registratore.
- L'audio non passa attraverso MIDI o Deck Control; continua a usare il backend audio e il routing selezionato.
- Un eventuale bridge esterno resta disponibile per protocolli non trasportabili via MIDI. Processi o adattatori specifici non vengono caricati come librerie native nel processo audio.
- Un adattatore Technics RS-TR515 può essere la prima implementazione di riferimento, mai un requisito del programma. Traduce il protocollo aperto in quello proprietario del deck; schema, distinta componenti, firmware e driver restano open source.
- I comandi pericolosi richiedono identità verificata, sessione armata e conferma. `Record` non viene inviato per errore a una porta MIDI generica e ogni comando ha timeout e stato esplicito.

## 12. Meter, gain e Trim

- Meter stereo pre/post gain con picco digitale, RMS e LUFS momentary, short-term e integrated.
- Il design deve distinguere sample peak da true peak; se il true peak non entra nella prima release, l'etichetta non deve suggerirlo.
- Analisi offline e meter realtime devono usare le stesse definizioni documentate.
- Gain non distruttivo per traccia.
- Tutte le tracce sono collegate inizialmente a un Trim comune; una traccia può essere sganciata e trimmata/regolata da sola.
- Trim selezionabile per picco, RMS o LUFS, con target esplicito, anteprima del gain e avviso di clipping.
- Il solo Trim non attiva limiter o compressione. Gli eventuali stadi dinamici di Prepare for Tape sono espliciti, bypassabili e rendicontati; picchi ancora oltre 0 dBFS bloccano il playback verso il deck finché non vengono risolti o autorizzati con override.
- RMS e LUFS descrivono la densità del programma; non vengono tradotti direttamente in “capacità del nastro” senza calibrazione.

## 13. Prepare for Tape

### Obiettivo e flusso

- Il percorso principale richiede tre azioni: **Analyze → Prepare All → Play to Tape**.
- L'analisi classifica ogni traccia come **Ready** (già adatta), **Adapt** (master da adattare), **Finish** (mix stereo che beneficia di rifinitura minima) o **Warning** (problema da non correggere in modo opaco).
- **Prepare All** calcola e propone le impostazioni per tutte le tracce; un solo **Apply All** le accetta, con possibilità di cambiare modalità, sganciare o correggere qualsiasi traccia.
- Le intensità **Gentle**, **Normal** e **Strong** restano tutte conservative: anche Strong non sostituisce un mastering creativo.
- L'elaborazione avviene in tempo reale durante il riversamento, viene salvata nel progetto e non modifica i file sorgente.
- Il confronto **Original/Prepared** è compensato in loudness per evitare che il segnale più forte sembri automaticamente migliore.

### Target e conservazione dell'intento

- Non esiste un target LUFS universale per la cassetta. LUFS integrated, short-term, RMS, picchi, crest factor e risposta del ritorno concorrono alla decisione.
- LUFS governa la coerenza percepita fra tracce; il ritorno misurato dal nastro determina il limite fisico e il margine consigliato della catena concreta.
- L'algoritmo conserva per quanto possibile le differenze intenzionali fra i brani e corregge automaticamente solo anomalie sufficientemente evidenti.
- Il report mostra almeno loudness misurata e suggerita, gain applicato, livello previsto sul meter del deck e margine verificato sul nastro. Se la catena non è calibrata, separa chiaramente stime digitali e dati analogici ignoti.

### Catena essenziale

- Catena concettuale: correzione DC/subsonica → gain → tone leggero → glue/density → peak control → uscita calibrata.
- La vista primaria espone Analyze, Prepare All, intensità, confronto e stato; gain, tone, glue, density e peak control vivono in un pannello avanzato richiudibile.
- Ogni stadio è bypassabile, leggibile e reversibile. Nessun processore dinamico opera senza essere dichiarato nel report della traccia.
- Peak Control può intervenire automaticamente solo entro una riduzione prudente, inizialmente 1–2 dB da validare con test d'ascolto. Oltre la soglia produce Warning e richiede una decisione anziché schiacciare il materiale.
- Clipping non risolto continua a bloccare il playback verso il deck; il comando di override deve essere esplicito e non trasforma l'avviso in un limiter nascosto.

## 14. Assistente di calibrazione

### Collegamento

App output → interfaccia output → deck input → nastro → deck output/monitor → interfaccia input → app.

### Principio automatic-first

- L'assistente chiede soltanto di cambiare i collegamenti quando indicato e di effettuare una volta l'allineamento fisico del deck a 0 VU.
- Nessuna misura software può dedurre da sola il livello analogico assoluto: serve il livello nominale documentato dell'interfaccia, una misura esterna oppure l'allineamento manuale a 0 VU. Questo limite viene spiegato, non nascosto.
- La procedura completa distingue tre stadi: loopback dell'interfaccia, percorso lineare del deck e percorso deck+cassetta.
- I test possono includere riferimento a 1 kHz, livelli progressivi, segnale multibanda e silenzio per misurare rispettivamente allineamento, margine, comportamento spettrale e rumore. Livelli e durata definitivi devono essere validati su hardware reale.

### Deck a tre testine

- Genera toni noti a livello inizialmente prudente.
- Acquisisce il tape monitor con ritardo, allinea invio e ritorno e misura i canali separatamente.
- Guida regolazione di livello e, se presente, bias; l'utente aziona fisicamente i controlli.

### Deck a due testine

- Genera e riproduce una sequenza di test identificabile.
- Guida registrazione, stop, riavvolgimento e riproduzione.
- Riconosce/allinea automaticamente la sequenza acquisita e la analizza.
- Se Deck Control espone le capacità necessarie, automatizza in sicurezza la sequenza Record → Stop → Rewind → Play; non tratta mai l'uscita durante la registrazione come monitor del nastro.

### Risultati

- Differenza di livello L/R, rumore, risposta in frequenza, distorsione e inizio della saturazione.
- Collegamento calibrato fra livello digitale e riferimento del meter del deck.
- Margine consigliato prudente e Trim suggerito per il programma.
- Risultati salvati come misura datata della combinazione interfaccia+deck+cassetta, senza sovrascrivere il preset di fabbrica.
- Preset e misure sono modificabili, esportabili/importabili; la provenienza dei valori è visibile: fabbrica, manuale, utente o misura. La prima release include profili generici sicuri e preset creati dall'utente; una libreria curata di modelli reali viene aggiunta soltanto con fonti documentate e versionamento dei dati.

La procedura non usa segnali forti senza conferma, mostra sempre i canali coinvolti e include un controllo contro loop/feedback prima di iniziare.

### Full Calibration e Quick Check

- **Full Calibration** crea una misura datata e ripetibile della combinazione routing+interfaccia+deck+cassetta; si ripete quando cambia un elemento della catena o la sua taratura.
- **Quick Check**, eseguito prima del riversamento, usa un test breve per verificare routing, corrispondenza L/R, gain, rumore anomalo e coerenza con il preset selezionato.
- Se il Quick Check rileva una differenza importante, l'avvio viene bloccato e l'interfaccia indica cosa correggere. **Proceed Anyway** resta disponibile come override esplicito e viene annotato nel progetto/log della sessione.
- Nei deck a tre testine la verifica del ritorno può avvenire in tempo reale dal tape monitor; con due testine l'assistente guida registrazione, riavvolgimento e riproduzione dello spezzone di prova.

## 15. Interfaccia

- Layout principale rack tecnico, ridimensionabile.
- Linguaggio visivo Fairy Tapes riusato come sistema interno, non soltanto imitato: pannello nero materico, serigrafia, ambra, riquadri con titolo sul bordo basso, controlli rack, viti, usura e nastro di carta. Densità e interazioni restano quelle di un'applicazione desktop.
- Due lati chiaramente separati, durata usata/residua e sforamento sempre visibili.
- Righe traccia leggibili con titolo, artista, durata, gain/link e pausa successiva.
- Drag con indicatore preciso della destinazione; equivalenti da tastiera e pulsanti.
- Cassetta/bobine usate per capacità e avanzamento, non come decorazione ingombrante.
- Quando lo spazio lo consente, il transport integra un disegno realistico della cassetta: bobine animate durante playback e preview, quantità di nastro coerente con l'avanzamento, lato/direzione attivi, contatore e tempo residuo. In finestre strette diventa una fascia compatta senza sottrarre le funzioni essenziali.
- I comandi principali richiamano i tasti meccanici di un registratore. Il loro stato distingue sempre fra comando software, azione manuale richiesta e comando hardware confermato da Deck Control.
- Transport e meter rimangono visibili mentre si lavora sulle liste.
- Viste/pannelli per Arrange, Levels/Prepare e Calibration; niente finta interfaccia hardware che nasconda campi tecnici.
- Stato di analisi, file mancanti, overflow e clipping hanno messaggi testuali oltre al colore.

## 16. File e salvataggio

- Il progetto conserva percorsi e identità dei file, ordine, pause, gain, analisi/cache referenziabile, routing logico, preset incorporati e misure.
- File mancanti non fanno perdere il progetto: restano come elementi risolvibili.
- Export M3U8 per A/B conserva l'ordine ma non può rappresentare pause arbitrarie o gain; l'app lo dichiara.
- L'export audio con pause e gain realmente renderizzati è fuori dalla prima release; la prima release riproduce in tempo reale ed esporta M3U8 con i limiti dichiarati.

## 17. Errori e sicurezza

- Nessuna modifica ai file sorgente.
- Salvataggi atomici e backup recuperabile del progetto precedente.
- Conferma prima di emettere toni di calibrazione; partenza a livello basso.
- Record hardware richiede armamento e conferma; perdita del driver o mancato acknowledgement porta il workflow in uno stato sicuro e visibile.
- Stop immediato accessibile sempre.
- Niente feedback input→output durante misura.
- Indicazione esplicita se il preset hardware è teorico e non misurato.
- Report esplicito di ogni elaborazione Prepare for Tape e di ogni override a un blocco di sicurezza.
- In caso di sample rate non supportato, l'app propone alternative prima di aprire lo stream.

## 18. Verifica

- Test unitari del modello, calcolo delle durate e tutte le strategie.
- Test a proprietà: nessun candidato supera i lati senza essere marcato; nessuna traccia viene duplicata o persa.
- Fixture con soluzioni note per confrontare ottimo e candidati.
- Test di ricostruzione delle transizioni dopo drag e spostamenti tra lati.
- Test DSP per RMS, picco, LUFS e gain con segnali sintetici e tolleranze dichiarate.
- Test DSP di ogni stadio Prepare for Tape, bypass bit-stable dove applicabile, compensazione di loudness e soglie di Warning.
- Fixture musicali con differenze intenzionali per verificare che Prepare All non appiattisca la sequenza a un unico LUFS.
- Test del generatore di silenzio e della timeline sample-accurate.
- Backend audio simulato per routing, device loss, underrun e calibrazione a due/tre testine.
- Test del Quick Check contro gain cambiato, canali invertiti, rumore aggiunto e preset errato; l'override deve essere registrato.
- Test UI senza schermo e rendering di screenshot, seguendo Swingers.
- Test del workflow Deck Control con simulatore capability-based: supporto completo, parziale, manuale, timeout, disconnessione e comando Record non armato.
- Test del protocollo MIDI SysEx con messaggi validi, identità errata, versioni incompatibili, pacchetti corrotti e porte MIDI non Deck Control.
- CI Linux/Windows/macOS; prove manuali su dispositivi multicanale reali prima di una release.

## 19. Milestone di prodotto

- **Milestone A — planner utilizzabile:** import e analisi dei file, cassette e durate, strategie di disposizione, drag-and-drop, pause per traccia, salvataggio progetto ed export M3U8.
- **Milestone B — riversamento:** device/channel routing, playback continuo dei lati, preview delle transizioni, silenzi reali, meter, gain e Trim collegato/individuale.
- **Milestone C — preparazione:** classificazione Ready/Adapt/Finish/Warning, Prepare All, confronto compensato, catena DSP essenziale e report trasparente.
- **Milestone D — calibrazione 1.0:** preset, loopback dell'interfaccia, ingresso di ritorno, assistente Full Calibration e Quick Check per due e tre testine, analisi L/R e raccomandazioni misurate. L'assistente completo fa parte dell'obiettivo 1.0, ma viene costruito dopo che planner e playback sono verificati.

Deck Control, adattatore Technics e open hardware sono una direzione approvata ma la loro milestone di consegna non è ancora assegnata. La 1.0 non deve dipendere dalla loro disponibilità e mantiene tutti i workflow manuali.

## 20. Decisioni lasciate al builder

- Nome definitivo del prodotto e identificatori bundle, da proporre coerentemente con Sweetspot Tools.
- Libreria/formato esatto del file progetto, purché versionato, leggibile e testabile.
- Algoritmo concreto di ricerca e soglia oltre cui passare dalla soluzione esatta a quella limitata.
- Struttura dettagliata delle code e dei buffer realtime.
- Set iniziale di formati audio, basato sui decoder JUCE disponibili e dichiarato chiaramente.
- Geometria finale del rack, affinata con mockup e test di usabilità.
- Strategia di packaging, firma e notarizzazione, da definire prima della release e non necessaria al primo prototipo interno.
