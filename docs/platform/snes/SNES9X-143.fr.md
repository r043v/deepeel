# Particularités de Snes9x 1.43 (v9 / snes9x-rr / improvement7)

Ce document recense les écarts matériels et comportements propres à **Snes9x 1.43** (cœur ASM i386 de la branche `snes9x-rr` / v9 utilisée pour les films `.smv` sur TASVideos) observés et reproduits pour synchroniser les rejeux TAS dans `deepeel` / `m0boy`.

**Règle d'architecture** : le cœur SNES de `m0boy` conserve les timings matériels officiels (65c816, bus, DRAM refresh, DMA, SPC700). Toutes les particularités listées ci-dessous sont isolées dans le profil de compatibilité `snes9x` (`DEEPEEL_TAS_SNES_COMPAT=snes9x`, activant `s9x_idle_skip`, `mdma_bulk`, `!spc_ports_in_ram`, l'état de mise sous tension et les hacks de ROM de Snes9x 1.43). Pour le profil `lsnes-v085` et les pilotes de rejeu, voir [DESYNC.fr.md](DESYNC.fr.md) ; pour le journal de synchronisation (Star Ocean, Illusion of Gaia), voir [SYNC.fr.md](SYNC.fr.md). Les sections 9 à 14 conservent le journal historique des diagnostics Illusion of Gaia ; la section 15 couvre S-DD1 et Star Ocean.

Les nombres cités dans ce document sont des observations de l'outil face au cœur Snes9x de référence, pas des mesures du matériel.

---

## 1. État initial à la mise sous tension

Contrairement à une SNES réelle (où les RAM sont indéterminées ou aléatoires) :

- **WRAM (128 Kio)** : remplie à `0x55` (`memmap.cpp`, reproduit dans `src/deepeel.c` et `src/mach/snes_machine.c`).
- **A-RAM (64 Kio, SPC700)** : initialisée par motif répété sur les 256 pages de 256 octets — blocs alternés de 32 octets (`0x20`) à `0x00` puis `0xFF` (`apu.cpp`, `S9xSoftResetAPU`).
- **ROM IPL SPC700** : les 64 octets de la ROM IPL sont copiés directement sous la fenêtre `$FFC0–$FFFF` de l'A-RAM, avec `$F1 = 0x80` (IPL mappée) et la signature prête `$AA/$BB` sur les ports de sortie dès le reset (`src/mach/snes_machine.c`).
- **CGRAM (512 octets)** : initialisée avec le dégradé déterministe de `S9xResetPPUCommon` (`ppu.cpp`).

---

## 2. Géométrie de ligne, horloges et absence de DRAM refresh

- **Longueur de scanline NTSC (`H_Max`)** : Snes9x 1.43 arrondit `SNES_CYCLES_PER_SCANLINE` à **1368 cycles maîtres** (`(63.695 µs × 3 579 545) × 6 + 0.5`), soit `228` cycles de base (×6) par ligne et `59 736` par trame NTSC (262 lignes), au lieu des **1364** cycles matériels (`snes.c:line_clock`).
- **Absence de rafraîchissement DRAM** : le matériel prélève **40 cycles maîtres** par scanline (y compris pendant le DMA), soit ~2,9 % du budget CPU. Snes9x 1.43 n'émule aucun rafraîchissement DRAM : l'intégralité des 1368 cycles va au S-CPU. Sur une longue boucle 65816 (ex. les 19 trames de décompression du changement de scène `f2833–f2852` d'*Illusion of Gaia*), ces 40 cycles/ligne font perdre une trame complète si on ne les coupe pas dans le profil `snes9x` (`m0boy/targets/snes/runtime/snes.c`).
- **Frontière HBlank** : `Settings.HBlankStart = (256 * H_Max) / 340` (`memmap.cpp`, soit `1030` cycles maîtres en NTSC, au lieu de `3/4 × H_Max = 1026`).

---

## 3. Facturation du S-CPU 65c816 (cœur ASM i386)

La référence Linux/Win32 de Snes9x 1.43 v9 linke le cœur assembleur `i386/cpuexec.S` + `i386/cpuops.S` + `i386/asmops.h` + `i386/asmaddr.h` (les fichiers C++ `cpuexec.cpp` / `cpuops.cpp` ne sont pas linkés dans cette configuration).

- **Table `MemorySpeed[]`** (`memmap.cpp`) :
  - Zones `$2000–$5FFF` uniquement (`n = 2..5`) en banques `$00–$3F` et `$80–$BF` : `ONE_CYCLE` (6).
  - Zone SRAM `$6000–$7FFF` (`n = 6..7`) : `SLOW_ONE_CYCLE` (8).
  - ROM haute `$80–$FF` (`$8000–$FFFF` et `$C0–$FF:$0000–$7FFF`) : `FastROMSpeed` (6 si `$420D` bit 0 est armé, sinon 8).
  - Tout le reste (WRAM, miroirs, ROM lente, anciens ports manette) : `SLOW_ONE_CYCLE` (8).
- **`CPU.MemSpeed`** : copié depuis `MemorySpeed[]` lors de `S9xSetPCBase` et facturé comme unité de fetch d'opcode et d'opérandes.
- **Coûts internes d'instructions** : plusieurs instructions ajoutent des constantes `$6` / `$12` (`ONE_CYCLE` / `TWO_CYCLES`) codées en dur dans les macros ASM (décalages, incréments, `TRB` `$14`/`$1C`, transferts `MVP`/`MVN` `$44`/`$54` à `3 × MemSpeed + 12` par octet déplacé, pile, tous les immédiats 16 bits dont `ADC #imm16` `$69` et `SBC #imm16` `$E9`, ainsi que `S9xOpcode_NMI`/`IRQ` qui facture `8` cycles par empilement/vecteur plus `12` internes = `60` en natif) ; `m0boy/targets/snes/runtime/snes_cpu.c` et `snes.c` les répliquent lorsque `s9x_idle_skip` est actif (et désactivent le recompilateur natif en profil `snes9x` pour conserver cette facturation exacte).

---

## 4. Détection d'attente CPU (`CPU_SHUTDOWN`)

Activée par défaut (`Settings.Shutdown = TRUE`, `i386/asmops.h:CPUShutdown`) :

- **Marquage** : toute lecture en RAM (WRAM `$7E–$7F`, miroir `$0000–$1FFF` en banques `$00–$3F`/`$80–$BF`, SRAM `$6000–$7FFF`) enregistre `WaitAddress = PCAtOpcodeStart`. Les lectures des registres `$4210` et `$4212` font de même dans `S9xGetCPU`.
- **Effacement** : `S9xSetByteWrapped` et `S9xSetWordWrapped` remettent `WaitAddress = 0` à chaque écriture du S-CPU. `INC A` et `DEC A` l'effacent aussi. En revanche, **`PLY` (et les autres `PL*`) ne remettent pas `WaitAddress` à zéro**.
- **Compteur de garde** : `WaitCounter` est incrémenté à chaque événement HBlank (`HBLANK_START` et `HBLANK_END`). Lorsqu'un branchement conditionnel pris (`BEQ`, `BNE`, `BMI`, `BPL`, `BCC`, `BCS`, `BVC`, `BVS`) saute exactement sur `WaitAddress` :
  - si `WaitCounter > 0`, il est ramené à `1` (s'il était `>= 2`) puis décrémenté ;
  - si `WaitCounter == 0` et qu'aucun `NMI_FLAG` ni `IRQ_PENDING_FLAG` n'est levé, `WaitAddress` passe à `0` et `CPU.Cycles` saute directement à `CPU.NextEvent` (`slice_end`), en exécutant l'APU jusqu'à ce point.
- **Faux positif matériel exploité par le jeu** : une boucle `PLY; BEQ -3` (comme le dépilement de la table de zéros en `$83:C6F6` à la trame 2891 d'*Illusion of Gaia*) déclenche `CPUShutdown` toutes les 2 itérations par demi-ligne (4 mots par scanline -> 63 scanlines pour 256 zéros au lieu de 8 sans saut). En mode pas-à-pas (`single_step`), `snes_run` doit compléter `machine.cpu.cycles = machine.slice_end` dès que `machine.smp_idle` est levé (`m0boy/targets/snes/runtime/snes.c`).
- **Curiosité du code ASM i386** : `i386/asmops.h:893` contient un typo historique `jp .NoCPUShutdown` (saut si parité paire de `WaitCounter - 2`) au lieu de `jmp`, ce qui peut faire tomber `WaitCounter` directement de `>= 2` à `0` en une passe lorsque la parité est impaire.

---

## 5. Report du dispatch NMI (`NMITriggerPoint`)

- **Armement** : Snes9x 1.43 arme le NMI au `HBLANK_END` de la ligne 224 (`V_Counter == PPU.ScreenHeight + FIRST_VISIBLE_LINE` après incrément, soit ligne 225) avec `CPU.NMICycleCount = CPU.NMITriggerPoint` (`4` par défaut, `memmap.cpp` / `cpuexec.S`).
- **Décompte** : `S9xMainLoop` décrémente `NMICycleCount` à chaque itération d'instruction ; le NMI ne part donc pas immédiatement, mais après la deuxième lecture de `$4210` qui observe le bit 7 dans une boucle d'attente classique.
- **Réplication** (`snes.c`, `snes_cpu.c`) : le profil `snes9x` arme `nmi_delay = 3` au hblank de la ligne 224 et sur une écriture de `$4200` bit 7 qui observe le vblank dans la fenêtre des lignes 225–239. Le réancrage à `2` sur une lecture `$4210` a été retiré (m0boy `ffdd48d`) : la lecture efface le drapeau sans déplacer l'interruption. Un NMI non pris est effacé à la ligne 1 (`nmi_pending`/`nmi_delay`), et le raccourci `NMI_DELAY` de la ligne vblank n'est pris que si `CPU.Cycles + dma_stolen` n'a pas déjà dépassé le HBlank courant (sinon les HBlank en retard sont drainés avant la reprise CPU/NMI, voir [SYNC.fr.md](SYNC.fr.md)).

---

## 6. DMA général en bloc (`S9xDoDMA`) et HDMA (`S9xDoHDMA`)

- **DMA A→B en bloc sans prefetch** : contrairement au matériel qui arbitre le bus octet par octet (avec un cycle de prefetch d'opcode et 18 cycles d'overhead), Snes9x 1.43 exécute **tout le canal DMA immédiatement** lors de l'écriture `$420B` (`dma.cpp:S9xDoDMA`) et facture en une fois `CPU.Cycles += SLOW_ONE_CYCLE * (count + 1)` (`8 × (count + 1)` cycles maîtres), puis rattrape les HBlanks dépassés (`while (CPU.Cycles > CPU.NextEvent) S9xDoHBlankProcessing()`). Les DMA multi-trames (ex. le clear WRAM `2 × 65 536` octets au boot `$82:9F2C`, soit 766,5 scanlines) reportent leur dépassement `CPU.Cycles > frame_end` sur les trames suivantes (`snes.c:FRAME_START`).
- **Pas de rattrapage SPC700 immédiat dans le DMA (harnais actuel)** : le
  bloc `#ifdef SPC700_C` de `dma.cpp` n'est pas actif dans le binaire de
  référence utilisé. `APU.Cycles` reste en arrière pendant le transfert ; les
  HBlank en retard sont drainés, puis `MainAsmLoop` rattrape l'APU après ces
  événements. Les timers WIP restent cadencés par les HBlank. Ne pas ajouter
  dans m0boy de rattrapage APU immédiat à `cpu.cycles + dma_stolen` dans le
  DMA : cela décale la phase dès les premiers transferts. Le détail du
  diagnostic (DMA multi-lignes, ligne 225) est dans [SYNC.fr.md](SYNC.fr.md).
- **DMA B→A gratuit en cycles (`dma.cpp:755–854`)** : `S9xDoDMA` lève `CPU.InDMA = TRUE` en entrée mais n'incrémente `CPU.Cycles += SLOW_ONE_CYCLE * (count + 1)` que dans la branche A→B (`!d->TransferDirection`). La branche `else` (transferts B→A, ex. lectures VRAM `$2139 → $7F` à `$82:8F37` à la trame 21 d'*Illusion of Gaia*) ne facture **aucun cycle CPU** (96 scanlines économisées par rapport au matériel).
- **HDMA indirect (`dma.cpp:987`)** : le rechargement du pointeur 16 bits en mode HDMA indirect facture `SLOW_ONE_CYCLE << 2` = **32 cycles maîtres** dans Snes9x 1.43 au lieu des 16 cycles matériels (`snes_ppu.c:snes_hdma_line`).
- Dans `m0boy`, `machine.mdma_bulk` et `machine.s9x_idle_skip` isolent ces comportements en profil `snes9x` (`snes_ppu.c`, `snes.c`), le cœur matériel conservant le découpage par tranche et les coûts réels.

---

## 7. S-SMP / SPC700, timers WIP et hacks par jeu

### 7.1 Hacks de vitesse APU par jeu (`memmap.cpp`, `S9xLoadROM`)

Snes9x 1.43 cadence le SPC700 en facturant `S9xAPUCycles[op] = len * IAPU.OneCycle` cycles maîtres par instruction dans `APU_EXECUTE` (`while (APU.Cycles <= CPU.Cycles)`).

- Par défaut : **`IAPU.OneCycle = 21`** (~1,024 MHz, cadence matérielle).
- **Patch dédié *Illusion of Gaia* / *Gaia Gensouki*** : lorsque l'en-tête étendu porte `ROMId = "JG"` (`$FFB2` en HiROM / `$7FB2` en LoROM, ou titre `"ILLUSION OF GAIA "` / `"GAIA GENSOUKI 1 "`), `memmap.cpp:3948` abaisse **`IAPU.OneCycle = 13`** (~1,65 MHz, soit ~1,62× plus rapide). Tout le téléversement audio au boot et les handshakes ultérieurs dépendent de ce facteur (`machine.s9x_apu_onecycle = 13` dans `m0boy/targets/snes/runtime/snes.c` et `machine.spc_clock_hz = 21477272 / 13` dans `src/mach/snes_machine.c`).
- **Patch *Star Ocean* (`ROMId "ARF"`), *Tales of Phantasia* (`"ATV"`), *Terranigma* (`"AQT"`), *Robotrek* (`"E9 "`), etc.** : `memmap.cpp:3952–3996` fixe **`IAPU.OneCycle = 15`**. Avec le facteur 21, le handshake S-SMP du boot de *Star Ocean* retarde la séquence d'environ 11 trames : l'appui A de la trame 222 (New Game) tombe avant l'écran titre et le film diverge. `snes_init` applique 15 pour ces ROMId ; c'est aussi cette valeur qui aligne les trames 71/138/169/222 sur Snes9x.

### 7.2 Timers SPC700 : mode WIP vs mode continu

L'octet `SyncFlags` de l'en-tête `.smv` pilote `Settings.UseWIPAPUTiming` (`MOVIE_SYNC_DATA_EXISTS = 0x01`, `MOVIE_SYNC_WIP1TIMING = 0x02`). Pour `halamantariel2-illugaia.smv`, `SyncFlags = 0x1e`, donc **`UseWIPAPUTiming = TRUE`**.

- **Mode WIP actif (`i386/cpuexec.S .hblank_end`, jumeau C++ `cpuexec.cpp:395`)** :
  - Exécuté une fois par scanline après incrément de `V_Counter`.
  - **Timer 2** : `APU.Timer[2] += 4` à chaque ligne ; tant que `Timer[2] >= Target[2]` (`RAM[0xFC]` ou `256` si 0), décrémente de `Target[2]` et incrémente `IAPU.RAM[0xFF] = (IAPU.RAM[0xFF] + 1) & 0xF`.
  - **Timers 0 et 1** : avancent de `1` **uniquement lorsque `V_Counter` post-incrément est impair** (`testb $1, V_Counter`). Sur atteinte de `Target` (`RAM[0xFA/0xFB]` ou `256`), remet `Timer` à 0 et incrémente `IAPU.RAM[0xFD/0xFE]` modulo 16.
  - **Stockage et remise à zéro** : les compteurs 4 bits résident directement dans `IAPU.RAM[0xFD..0xFF]` ; toute lecture par le SPC700 (`apumem.h:S9xAPUGetByte/Z`) retourne la valeur **et remet l'octet RAM à 0**, de même que tout front montant du bit d'activation dans `$F1` (`apu.cpp:S9xSetAPUControl`).
  - `S9xUpdateAPUTimer()` retourne immédiatement lorsque `UseWIPAPUTiming == TRUE`.
- **Mode continu (`UseWIPAPUTiming == FALSE`)** : `S9xUpdateAPUTimer` avance T2 par pas de `3 366 142` (`SNES_APUTIMER2_CYCLEx10000`) et T0/T1 tous les 8 ticks T2. Non utilisé lorsque `MOVIE_SYNC_WIP1TIMING` est présent.

### 7.3 Politique des ports audio `$F4–$F7` / `$2140–$2143`

- **Écritures SPC700 vers `$F4–$F7`** (`apumem.h:S9xAPUSetByte`) : Snes9x écrit uniquement dans `APU.OutPorts[0..3]` sans modifier `IAPU.RAM[0xF4..0xF7]` (contrairement au matériel et à bsnes/lsnes où l'A-RAM sous-jacente est écrite). Piloté par `machine.spc_ports_in_ram = 0` en profil `snes9x`.
- **Écritures S-CPU vers `$2140–$2143`** (`ppu.cpp:S9xSetPPU`) : Snes9x miroite l'octet dans l'A-RAM et réarme `IAPU.APUExecuting = TRUE`.

### 7.4 Détection d'attente APU (`SPC700_SHUTDOWN`) et boucle `.apuloop`

- **Pénalité des branchements SPC700 pris** (`spc700.cpp`) : tout branchement conditionnel pris (`BPL`, `BMI`, `BCC`, `BCS`, `BNE`, `BEQ`, `BVC`, `BVS`, `BBS`, `BBC`, `CBNE`, `DBNZ`) ajoute `IAPU.TwoCycles` (`+2 × OneCycle`).
- **Armement** : toute lecture SPC700 d'un port `$F4–$F7` ou d'un compteur timer `$FD–$FF` décale l'adresse de l'opcode dans une file à deux emplacements (`WaitAddress2 = WaitAddress1; WaitAddress1 = PC`). Les branchements armés sont `BPL`, `BMI`, `BNE`, `BEQ`, `BCC`, `BCS`, ainsi que **`CBNE dp` (`$2E`) et `CBNE dp+X` (`$DE`)** (`spc700.cpp:1493,1509`). Les instructions `INC`/`DEC` côté SPC700 incrémentent `WaitCounter`.
- **Déclenchement** : une fois `WaitCounter == 0` :
  - si le S-CPU exécute (`CPUExecuting == TRUE`), Snes9x gèle uniquement l'APU (`APUExecuting = FALSE`) sans faire sauter l'horloge du S-CPU ;
  - si le S-CPU est en `WAI` (`CPUExecuting == FALSE`), l'APU et le S-CPU sautent directement au `NextEvent`.
- **Boucle `.apuloop` dans `i386/cpuexec.S:98–127`** :
  - `APU_EXECUTE` tourne en tête de chaque instruction 65816 (et **non** au milieu de `S9xGetPPU`/`S9xSetPPU`), dès que `APU.Cycles <= CPU.Cycles` (`credit >= 0`).
  - `.L9` teste `APUExecuting` **une seule fois à l'entrée** ; la boucle interne `jmp .apuloop` ne revérifie **jamais** `APUExecuting`, si bien qu'un `APUShutdown()` déclenché au milieu d'un rattrapage continue d'exécuter des instructions SPC700 jusqu'à épuiser tout le crédit (`APU.Cycles > CPU.Cycles`).
  - Tant que `APUExecuting == FALSE`, `APU.Cycles` reste figé pendant la scanline puis est remis à **`0` à `.hblank_end`** (`i386/cpuexec.S:372–378`) juste avant le bloc WIP timers : un réveil en milieu de scanline par un accès `$2140–$2143` confère donc au SPC700 le crédit écoulé depuis le début de la scanline.

---

## 8. Format `.smv` et frontière de capture/verrouillage manette

Dans Snes9x 1.43 (`movie.cpp`, `ppu.cpp`, `cpuexec.S`) :

1. Un fichier `.smv` de `N` trames contient **`N + 1` échantillons** d'entrée (`ControllerDataOffset`, 2 octets par manette active) :
   - **Échantillon 0** : état initial lu à l'ouverture du film (`S9xMovieOpen` -> `read_frame_controller_data()`), actif avant la première ligne 224.
   - **Échantillon `f` (`1 <= f <= N`)** : lu par `S9xUpdateJoypadButtons()` -> `S9xMovieUpdate()` au **`V_Counter == 224`** (`PPU.ScreenHeight`) de la trame `f`, juste avant le VBlank (ligne 225).
2. **`S9xUpdateJoypadMemory()`** recopie `IPPU.Joypads[]` dans `$4218/$4219` à **`V_Counter == 227`** (`PPU.ScreenHeight + 3`), après le déclenchement du NMI (ligne 225).
3. **Alignement dans `deepeel`** (`src/platform/snes/movie.c`, `src/deepeel.c`) :
   - La frontière `snes9x-compatibility` coupe la trame à la **scanline 224** (avant le VBlank 225) et est appliquée par défaut aux films Snes9x.
   - `smv()` conserve l'échantillon 0 en `masks[0]` (sans sauter `+ 2`), afin que `f = 0` applique l'échantillon 0 au démarrage et que chaque passage à la ligne 224 (`f = 1, 2, ...`) verrouille l'échantillon `f` avant le VBlank de la trame `f`. Sauter l'échantillon 0 décalait toutes les entrées d'une trame complète en avance.

## 9. Diagnostic du film 859M

L'API TASVideos donne Snes9x 1.43 v9 et 465 558 trames pour la publication
859M. Les captures DSY2 de diagnostic utilisent le harnais natif Snes9x-rr
1.43 à cœur i386. Le rapport indique la ligne 224 pour le profil Snes9x.
Pour borner le coût d'un rejeu long, `deepeel desync run` désactive
l'enregistreur de vol du candidat et n'active les traces d'échanges APU
qu'avec `--apu-trace`.

La campagne simultanée 859M / 360M écrivait les deux films dans le même
`flight/jump/` quand `DEEPEEL_FLIGHT_DIR` était défini. L'index contenait
deux lignes pour une même trame et le dernier film à écrire remplaçait
l'état du premier. Chaque tâche film utilise désormais un sous-dossier
distinct. Pour diagnostiquer une ancienne campagne, reprendre les
instantanés de `data/<tâche>/snaps/` après avoir identifié le film dans
le journal de la tâche.

Avec les instantanés du 859M, les captures concordent en WRAM, VRAM, OAM
et CGRAM aux trames 27 000 et 28 000. La première divergence durable
observée est à la trame 28 453. Le S-CPU lit déjà `$FF` sur `$2141` dans
le candidat à la trame 28 452 (`$83:A02D`). La référence termine la
transition musicale après cette lecture et le jeu avance avec une trame
de retard.

Le décalage se forme dans le séquenceur SPC700. À la trame 22 328, autour
d'un DMA VRAM qui franchit plusieurs fins de ligne, la référence finit sa
boucle d'initialisation et lit les compteurs WIP `$FD/$FE` plus tôt. Le
tick qui coïncide avec le passage de la cadence `$53` de 23 à 32 est
appliqué à l'ancienne cadence côté candidat. L'accumulateur `$51` vaut
alors 19 au lieu de 28. Le passage suivant de 32 à 28 porte le décalage
à −13 modulo 256. À la trame 27 253, l'acquittement du téléversement
audio tombe aux lignes 37 et 73 respectivement dans la référence et le
candidat. Une sonde qui remet uniquement `$51` à la phase de référence
à la trame 27 000 élimine la divergence de 28 453. Les échantillons des
quatre mémoires concordent jusqu'à 32 000, puis une autre divergence
apparaît.

Le rattrapage après le DMA VRAM de 2 048 octets à la ligne 234 rétablit
la phase du séquenceur. Après reprise à la trame 22 200, les valeurs de
`$51` sont 28, 60 puis 92 aux trames 22 329 à 22 331, identiques à la
référence.


À la trame 32 216, la boucle d'attente NMI en `$82:804D` lisait
`$4210` sans armer `CPUShutdown` côté candidat. La fenêtre de
dépaquetage `PLY; BEQ` en `$83:C6F6` se terminait assez tôt pour que
le jeu passe dans le VBlank une trame avant la référence. `$7E:0036`
restait alors en avance et la divergence visuelle reprenait à la
trame 33 026. Avec le marquage des deux registres, WRAM, VRAM, OAM
et CGRAM concordent aux trames 32 211 à 32 230 et aux échantillons
jusqu'à 38 000. Le correctif DMA passe également la fenêtre complète
28 447 à 28 455.


Les échantillons des quatre mémoires concordent ensuite jusqu'à 54 000.
À la trame 54 633, le `BRA` en `$82:8D84` retourne sur une lecture
indirecte en RAM en `$82:8D46`. Le candidat déclenchait à tort
`CPUShutdown` sur ce branchement et retardait la décompression de
environ 25 000 cycles maîtres. Les handlers i386
de `BRA`, `BCC` et `BCS` omettent l'appel, présent dans le cœur C++.
L'alignement sur i386 élimine la divergence de 54 633 à 54 644. Un
autre écart reste visible à 54 649.


À la trame 54 647, une écriture en WRAM laissait survivre la marque
d'attente du candidat. Le `BNE` en `$83:EB88` provoquait alors un saut
à l'événement HBlank et ajoutait 640 cycles d'écart. Lue au-delà de
l'entrée en VBlank, la lecture de purge de `$4210` en `$82:8049`
effaçait le drapeau avant la boucle de scrutation, qui attendait ainsi
une trame de plus. Avec l'effacement de la marque par les écritures
du S-CPU, les quatre mémoires concordent sur toute la fenêtre
54 629–54 700. Sur la vérification 40 665–40 760 après reprise,
il reste un écart transitoire de WRAM à 40 736, résorbé à la trame
suivante.

### Transfert audio à la trame 40 672 du 859M

Le S-CPU émet le dernier acquittement du transfert en `$82:9165`
avec 252 cycles maîtres de retard dans le rejeu antérieur. Sa lecture
de purge de `$4210` en `$82:8049` tombe alors à la ligne 225 au lieu
de la ligne 224 et efface le drapeau que le jeu attend ensuite.

Le profil convertissait séparément le temps du S-CPU et le coût des
instructions SPC700 en ticks audio. L'arrondi changeait l'ordre des
instructions et des accès aux ports aux limites de cette unité. Le
profil garde désormais le prochain instant SPC700 en cycles maîtres
relatifs à la ligne. Le cœur i386 exécute le SPC700 tant que son horloge
ne dépasse pas celle du S-CPU, y compris au retour d'un DMA. Lors d'un
arrêt du S-CPU, la boucle dédiée avance d'abord d'une instruction puis
s'arrête dès que l'horloge atteint le prochain événement. Le DSP
conserve sa cadence d'échantillonnage et le profil matériel conserve son
ordonnanceur. Les anciens instantanés restent lisibles. Un ancien
instantané du profil Snes9x amorce la nouvelle horloge SPC700 au début
de la ligne, car l'ancien accumulateur ne contient pas la phase exacte.

Deux rejeux depuis le démarrage concordent en WRAM, VRAM, OAM et CGRAM
aux trames 40 669–40 675. À la trame 40 672, les deux cœurs renvoient
`$02` aux scrutations de la ligne 224, puis `$82` à la première
lecture de `$4210` sur la ligne 225 (cycle 68 dans le harnais i386 rr,
cycle 50 dans m0boy). Le rejeu par instruction couvre aussi la fenêtre
40 665–40 760. Il subsiste un écart de WRAM à 40 736 qui disparaît à
40 737. La synchronisation du film entier reste à vérifier.

`deepeel desync run --timing-trace` capture les instructions du S-CPU
et du SPC700 et les accès MMIO dans le même repère. Pour retrouver les
lectures de `$4210`, utiliser le comparateur de chronologie décrit
dans [DESYNC.fr.md](DESYNC.fr.md).

Après reconstruction du harnais depuis les sources rr vierges, la
fenêtre 40 669–40 675 concorde de nouveau sur les quatre mémoires.
Dans le rejeu échantillonné toutes les mille trames de 40 000 à
60 000, le premier autre écart observé est en WRAM à 49 000,
à l'adresse `$7E:01D0`. L'échantillonnage ne date pas son apparition.

Sur le rejeu froid final, dans la fenêtre 59 000–60 000 capturée
toutes les cinq trames, la première différence est en WRAM à 59 245
(`$7E:01E8`, `$6D` dans le harnais et `$6E` dans m0boy).
La CGRAM diverge à l'échantillon 59 250. À 60 000, les quatre
mémoires diffèrent.

### Descripteur HDMA et transfert audio vers 59 245

La capture de chaque trame date le premier écart de WRAM à 59 244
(`$7E:01E8`, `$35` dans le harnais et `$36` dans m0boy).
L'écart d'exécution apparaît dès 59 241. À la ligne 224, le HDMA
recharge un descripteur en RAM après le `CMP` en `$82:91A4`.
Dans Snes9x rr i386, `S9xGetByte` marque le dernier PC même si
`CPU.InDMA` est actif. Le `BNE` suivant peut alors déclencher
`CPUShutdown`. Le profil m0boy omettait la marque sur les lectures
de descripteur et de pointeur indirect.

À la ligne 256, au premier `BEQ` en `$83:C6F7`, le compteur vaut
63 côté référence et 387 côté candidat. Le handler i386 teste la
parité du résultat de la comparaison avec 2. Cette différence fait
exécuter un `PLY` de plus au candidat. Le dépilement se termine
plus tôt et le transfert audio suivant commence en avance. La
capture `deepeel desync timing --events` expose désormais l'état
d'attente qui départage ces branches.

Le profil historique place le HBlank NTSC au cycle maître 1 024 et
facture le HDMA dans le compteur du S-CPU en conservant la phase
courante. L'ancien accumulateur DMA indépendant décalait la fin de
la boucle de scrutation. À la trame 43 684, le dernier passage du
`BPL` en `$82:8051` intervient désormais au cycle 1 364 de la
ligne 224 dans les deux cœurs. Sans cette correction, le candidat
exécutait ce passage sur la ligne 225, ce qui modifiait le compteur
d'attente lors de l'entrée en NMI.

Avec ces corrections et le marquage des lectures HDMA, les captures
depuis le démarrage concordent en WRAM, VRAM, OAM et CGRAM sur les
trames 43 672–43 692 et 59 240–59 270 du film 859M, face au harnais
Snes9x rr i386. Un essai facturant aussi le DMA général dans le
compteur du S-CPU donne les mêmes quatre mémoires sur la fenêtre
59 240–59 270. Cet essai reste écarté du profil.

### Lecture absolue à cheval sur deux banques à 7 713

À la ligne 53, `LDA $0000,Y` en `$83:CA72` utilise `Y=$FFFF`
et charge un mot. Le profil de référence lit son octet haut dans
la banque suivante. L'ancien interpréteur m0boy revenait au début
de la banque courante et chargeait `$F000` au lieu de `$0000`.
Le `BMI` en `$83:CA75` bifurquait et laissait cinq octets de
WRAM différents sur plusieurs milliers de trames.

L'interpréteur et le code généré utilisent l'adresse sur 24 bits
pour les accès absolus. La retenue de l'index et celle de l'octet
haut du mot se propagent à la banque. Cette correction relève du
cœur 65816. Les deux rejeux concordent sur les quatre mémoires
pour chacune des 26 trames de 7 697 à 7 722. La commande
`deepeel desync timing --sequence pc` localise le premier changement
de chemin, puis `--events` permet de comparer l'accumulateur au
branchement.

### Acquittement audio à 106 389

Après la correction 65816, les captures de WRAM, VRAM, OAM et CGRAM
prises toutes les 250 trames concordent de 672 à 106 172. Un rejeu
capturé trame par trame observe le prochain écart à 106 389 en WRAM.
À la ligne 197, le S-CPU attend la réponse à sa commande `$F0`.
Sur le passage en `$82:8BAC` au cycle maître 1 148, la référence
lit encore `$01` sur `$2140` et m0boy lit déjà `$00`. Le nombre
de tours d'attente et la pile divergent. Le transfert audio
ultérieur décale le jeu à partir de 106 393.

Le SPC700 a déjà une phase différente avant cette commande. Dans
la boucle en `$049B`–`$049D`, l'accumulateur diffère alors que les
deux instructions ont les mêmes horloges. La comparaison ciblée
`--domain aram --range aram:0x51:0x52` borne l'apparition de l'écart de
phase entre les échantillons 104 172 et 104 422.

## 10. Démarrage sans manette et NMI natif

L'attract se compare depuis la mise sous tension avec
`deepeel desync run --boot --platform snes`, le harnais Snes9x 1.43 rr
i386 et `--image` aux trames voulues. Le profil de compatibilité et le
mode natif utilisent tous deux la ligne 224 comme repère sur ce jeu.
Comparer le mode natif avec `--compat native`. Les timings et l'état
initial du profil expliquent une partie des écarts entre les deux
modes.

Le commit m0boy `c562512`, qui déplace l'armement du NMI du profil
Snes9x à la fin du HBlank précédent, avait retiré l'armement de VBlank
du chemin natif. Quand le jeu laissait le bit 7 de `$4200` actif, la
routine de NMI ne s'exécutait plus à chaque trame. Dans *Illusion of
Gaia*, cela affectait l'introduction et ses transferts graphiques.
Le rendu natif avant correction montre les mêmes tuiles corrompues aux
trames 8 901, 9 001 et 9 101, pendant que la référence enchaîne le
temple et le disque.

La correction m0boy `7575ffd` rétablit l'armement au terme du délai de
VBlank en mode natif. Le test de runtime vérifie que le gestionnaire
NMI est exécuté exactement une fois sur la première trame après
activation. Le profil Snes9x conserve son point d'armement propre.

Après correction, le mode natif affiche de nouveau le disque, la
séquence de l'île et l'écran titre complet. Les 2 015 images
consécutives du titre corrigé, de 10 486 à 12 500, sont identiques
entre elles. Aux 16 repères communs de 11 001 à 12 500, la VRAM,
l'OAM et la CGRAM concordent avec Snes9x rr. Les transitions du
démarrage natif restent décalées en nombre de trames.

Le flux DSY2 du profil Snes9x, échantillonné toutes les 100 trames
jusqu'à 12 500, reste identique avant et après la correction du NMI
natif. Face à Snes9x rr, sa VRAM concorde aux 126 repères capturés.
Le premier écart de WRAM échantillonné se trouve à la trame 101
(`$0036`, référence `$14`, candidat `$13`). Les quatre mémoires
concordent toujours aux trames 672–675 du film 859M.

## 11. Reprise du SPC700 pendant un transfert MVN

Sur 859M, `desync timing --sequence pc --sequence cpu_clock` situe le
premier écart d'exécution de la trame 104 233 à la ligne 4. En
`$82:0403`, Snes9x rr reprend l'opcode `MVN` pour l'octet suivant
à 976 cycles maître. m0boy exécutait le transfert entier de 2 048
octets d'un bloc et reprenait en `$82:0406` à la ligne 82.

En conséquence, le SPC700 lit le compteur `$FD` à la ligne 82 et
récupère 3 au lieu de 1 à la ligne 9. Le `MUL YA` en `$0473`
produit alors `$00C0` au lieu de `$0040` dans YA. Cette différence
précède l'écart de phase observé en A-RAM, puis l'écart de réponse
au port CPU `$2140` à 106 389.

m0boy `e30cc31` rend au planificateur la main après chaque octet de
`MVN` et de `MVP`, dans l'interpréteur et le code recompilé. Le
PC reste sur l'opcode jusqu'au passage de A à `$FFFF`, ce qui permet
aux interruptions de suspendre et reprendre le transfert. Le profil
Snes9x conserve ses coûts par octet. Le test du runtime vérifie l'état
intermédiaire du transfert et sa reprise.

Avec la correction, les 441 captures de 859M, prises toutes les 250
trames de 672 à 110 672, concordent avec Snes9x rr en WRAM, VRAM, OAM
et CGRAM. Le passage dépasse les deux symptômes repérés à 106 389
dans la trace et autour de 109 000 à l'écran. Le correctif
`371e858` préserve aussi le PC de reprise dans le code recompilé
lorsqu'un octet épuise le budget ou démarre un DMA.

À 104 233, les traces corrigées concordent sur la séquence des PC
et les cycles du CPU, ainsi que sur les PC, accumulateurs et lignes
du SPC700. L'octet `$0051` d'A-RAM concorde aux huit captures
consécutives de 104 230 à 104 237 ainsi qu'aux 441 repères espacés.

## 12. Repérage du décrochage de 360M

Avec le même correctif et le pilote Snes9x 1.43 rr, les captures
espacées de 250 trames jusqu'à 205 001 montrent deux écarts isolés de
WRAM, à 167 001 et 180 251. Le premier écart persistant de WRAM et
d'A-RAM basse apparaît entre 201 001 et 201 251. À 201 751, la VRAM,
l'OAM et la CGRAM ont également décroché. Les repères proviennent
de `output/gaia-360m-reference-205k` et
`output/gaia-360m-block-move-205k`.

La capture dense situe le premier écart de WRAM durable à 201 006.
À 201 004, ligne 80, les deux CPU exécutent `DEY` en `$80:AE43`
à 1 164 cycles maîtres. L'assembleur i386 de Snes9x efface
`WaitAddress` sur `INX`, `DEX`, `INY` et `DEY`. m0boy
conservait la marque provenant du `LDA` en `$80:AE3B`. Le `BNE`
en `$80:AE44` saute en `$80:AE42`, où le HDMA a rafraîchi la marque, et ramène
`WaitCounter` à 1 côté candidat, pendant qu'il reste à 12 côté
référence. L'écart de 11 persiste jusqu'au début de 201 005.
À la ligne 7 de cette trame, il change la parité testée par
`CPUShutdown` et avance d'une instruction le dépilement. Plus
loin, la boucle en `$82:9138` n'observe plus la même réponse à
`$2140` au même instant. La conservation de la marque est corrigée côté profil
Snes9x par m0boy `80d737f`.

Deux écarts de phase supplémentaires sont corrigés dans le même
profil. m0boy `f85db78` facture chaque cycle du DMA sur l'horloge
du S-CPU, y compris les restes de 2 ou 4 cycles maîtres. m0boy
`28cb8e3` reproduit le passage direct de l'entrée d'interruption
au premier opcode du gestionnaire. À 201 003, ligne 225, le
SPC700 candidat rattrapait son retard à 138 cycles maîtres, avant
le `JML` en `$00:800B`. La boucle i386 exécute ce `JML` en
premier et appelle le SPC700 à 170 cycles.

Sur 859M, une nouvelle comparaison dense place le décrochage
suivant à 176 789, en WRAM `$000E`. L'A-RAM basse décroche à
176 790. La capture de référence est dans
`output/gaia-859m-177k-dense`.

Avec la facturation exacte du DMA seule, les cinq repères communs
entre 176 672 et 177 672 concordent en WRAM, VRAM, OAM, CGRAM et
dans les 240 premiers octets d'A-RAM. Avec la correction d'entrée
d'interruption en plus, les neuf trames consécutives de 176 784 à
176 792 concordent dans ces domaines.

La trace montre encore un écart transitoire à 176 789 malgré la
concordance des captures mémoire. À la ligne 225, le premier
`LDA $4210` remet à 2 le délai d'interruption de m0boy, alors
que l'assembleur i386 décompte les itérations depuis le HBlank
sans modifier le délai lors de cette lecture. La référence entre
en `$00:800B` à 122 cycles maîtres, tandis que m0boy exécute une
lecture supplémentaire de `$4210` en `$82:8053` et entre à 152.
Le commit m0boy `ffdd48d` retire le réancrage à la lecture
décrit dans la section sur le NMI. Le test vérifie que lire
`$4210` efface le drapeau sans déplacer l'interruption.

Après correction de la marque d'attente, la trace de 360M
concorde à 201 004 sur `WaitAddress` effacé après `DEY` et
`WaitCounter` à 12 après le `BNE`. Les 26 repères communs de
201 001 à 201 251, espacés de 10 trames, concordent en WRAM,
VRAM, OAM et CGRAM. Sur 859M, les 27 captures consécutives de
176 784 à 176 810 concordent sur les 240 premiers octets
d'A-RAM avec les mêmes corrections.

Après retrait du réancrage, les PC du S-CPU et leurs horloges
sont identiques à ceux de Snes9x 1.43 rr sur la ligne 225 de la trame 176 789.
Les neuf captures consécutives du passage restent identiques
en WRAM, VRAM, OAM, CGRAM et dans les 240 premiers octets
d'A-RAM.

Avec les quatre corrections du profil et les transferts octet
par octet, 360M concorde en WRAM, VRAM, OAM et CGRAM aux 821
repères espacés de 250 trames jusqu'à 205 001. La comparaison
inclut les deux écarts isolés signalés plus haut ainsi que le
décrochage durable de 201 006.

## 13. Vérification des films complets

Avec m0boy `ffdd48d`, les deux films ont été rejoués jusqu'à leur
dernière trame et comparés à Snes9x 1.43 rr i386. La WRAM, la VRAM,
l'OAM, la CGRAM et les 240 premiers octets d'A-RAM concordent à
chaque repère commun, échantillonné toutes les 1 000 trames avec
capture explicite de la dernière trame.

| Film | Premier repère | Dernière trame | Repères concordants |
|---|---:|---:|---:|
| 360M (1.43) | 1 | 456 745 | 458 |
| 859M (1.43 v9) | 672 | 465 558 | 466 |

Les flux de référence sont dans `output/gaia-360m-reference-full`
et `output/gaia-859m-reference-full`. Les flux m0boy correspondants
sont dans `output/gaia-360m-nmi-anchor-full` et
`output/gaia-859m-nmi-anchor-full`.

## 14. Optimisation du cœur et campagne de couverture

Le rendu par ligne partage les lectures de carte et de plans sur les pixels
d'une même rangée de tuile hors mosaïque et offset par tuile. Il prépare les
intensités RGB une fois par ligne et calcule uniquement les fenêtres
consultées. Pour le LoROM simple, deepeel récupère les octets contigus d'une
instruction en un seul accès à la ROM. Les travailleurs sans image à publier
sautent la composition des pixels en conservant les indicateurs de sprites.

Sur 6 000 trames d’Illusion of Gaia en interprétation native avec rendu,
le temps CPU utilisateur moyen de deux passages est passé de 27,19 s à
23,60 s. Les empreintes de l’état, de l’image et de l’audio sont identiques.

Les 100 000 lignes de rendu comparées à la version précédente, avec les huit
modes graphiques, donnent les mêmes pixels et les mêmes indicateurs de
débordement des sprites. Sur les deux films, les 21 repères du test après
optimisation concordent avec la référence i386 en WRAM, VRAM, OAM, CGRAM et
dans les 240 premiers octets d'A-RAM. Le test va jusqu'à 20 001 pour 360M
et 20 672 pour 859M.

La campagne `output/gaia-1.43-livecoverage-fast` rejoue 360M et 859M
jusqu'au bout, y compris pendant une stagnation de la couverture. Les films
fournissent des checkpoints à la campagne, et les sessions attract
alimentent la carte et la fenêtre sans en fournir. Fermer la fenêtre
déclenche la fusion de la couverture et l'écriture du PNG final.

## 15. S-DD1 de *Star Ocean* : pack pré-décompressé

Snes9x 1.43 (`dma.cpp`, `unix/unix.cpp`, `win32/win32.cpp`) gère deux
chemins S-DD1 :

- **pack pré-décompressé** (`Settings.SDD1Pack = FALSE`) : Snes9x charge
  `SDD1GFX.IDX` et `SDD1GFX.DAT` depuis le répertoire configuré
  (`SDD1_pack` / `GUI.StarOceanPack`) ; l'index de 12 octets par entrée
  porte la clé `((adresse 20 bits) << 4) | banque MMC`, l'offset dans le
  `.dat` et la longueur. C'est le format attendu par le lecteur d'origine
  (`unix.cpp:S9xLoadSDD1Data`, `win32.cpp:S9xLoadSDD1Data`).
- **décompression à la volée** (`Settings.SDD1Pack = TRUE`, `SDD1_DECOMP`) :
  `SDD1_decompress` relit le flux compressé depuis la ROM au moment du DMA.

Le harnais de référence sans interface (`tools/snes9x_ref/harness.cpp`)
charge le pack placé à côté de la ROM (ou dans `DEEPEEL_SDD1_PACK_DIR`),
puis bascule sur `Settings.SDD1Pack = TRUE` en son absence. Avec le pack,
le rendu de la salle en jeu de *Star Ocean* à la trame 11 280 est identique
au candidat (0 pixel divergent au seuil 16/255, même ordre d'écran) ; sans
lui, le chemin à la volée de Snes9x 1.43 produit des tuiles corrompues.
Le chemin à la volée reste utile pour l'horloge CPU/APU mais ne doit pas
servir de référence de rendu sur ce jeu.

## 16. Color math : couleur fixe, backdrop et bit half

Dans Snes9x 1.43 (`gfx.cpp`, `S9xUpdateScreen`), la passe de backdrop et les
rendus de tuiles traitent la couleur fixe comme un opérande à part :

- en mode couleur fixe (`CGWSEL` bit 1 = 0, pas de sous-écran), le backdrop
  principal est calculé par `back_fixed = COLOR_ADD/SUB(back, FixedColour)` :
  le bit half (`CGADSUB` bit 6) est ignoré pour cette passe ;
- en mode sous-écran (`CGWSEL` bit 1 = 1), un pixel de backdrop du sous-écran
  (profondeur 1) représente la couleur fixe et sélectionne aussi l'add/sub
  fixe complet, pour les couches comme pour le backdrop principal ;
- un pixel réel du sous-écran reçoit, lui, la demi-opération (`COLOR_ADD1_2`,
  `COLOR_SUB1_2`).

m0boy isole ce comportement dans `snes_ppu.c` (`math_dots`) : le bit half est
désactivé quand l'opérande est la couleur fixe et que la couche principale est
le backdrop ou que le backdrop du sous-écran est utilisé. Le test
`window_math_test` couvre le cas backdrop + half (`$2131 = 0x60`). Sur Star
Ocean, ce correctif a ramené l'écran de la trame 180 771 de 3 173 pixels
divergents (>16) à 0 ; le film complet se termine sans divergence d'écran au
seuil 5 % (voir [SYNC.fr.md](SYNC.fr.md)).

## 17. Capture d'écran du harnais de référence

Le harnais `tools/snes9x_ref/harness.cpp` écrit l'image PPM et le flux DSC1
dans `S9xDeinitUpdate`, après le `FLUSH_REDRAW` de fin de trame, et non au
`S9xMovieFrameHook` (qui arrive une ligne plus tôt, avant `RenderLine(223)`
et avant le flush). Comme les écritures HDMA/color math par ligne déclenchent
un flush anticipé, capturer au hook mélangeait le haut de la trame suivante et
le bas de la précédente (faux positif de la trame 132 870 de Star Ocean).
Le harnais charge aussi le pack S-DD1 pré-décompressé (`SDD1GFX.IDX/DAT`) et
choisit le rendu RGB565. Détail et vérifications : [SYNC.fr.md](SYNC.fr.md).
