# Particularités de Snes9x 1.43 (v9 / snes9x-rr)

Ce document recense les écarts matériels et comportements propres à **Snes9x 1.43** (cœur ASM i386 de la branche `snes9x-rr` / v9 utilisée pour les films `.smv` sur TASVideos) observés et reproduits pour synchroniser les rejeux TAS dans `deepeel` / `m0boy`.

**Règle d'architecture** : le cœur SNES de `m0boy` conserve les timings matériels officiels (65c816, bus, DRAM refresh, DMA, SPC700). Toutes les particularités listées ci-dessous sont isolées dans le profil de compatibilité `snes9x` (`DEEPEEL_TAS_SNES_COMPAT=snes9x`, activant `s9x_idle_skip`, `mdma_bulk`, `!spc_ports_in_ram`, l'état de mise sous tension et les hacks de ROM de Snes9x 1.43).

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
- **Frontière HBlank** : `Settings.HBlankStart = (256 * H_Max) / 340` (`memmap.cpp`).

---

## 3. Facturation du S-CPU 65c816 (cœur ASM i386)

La référence Linux/Win32 de Snes9x 1.43 v9 linke le cœur assembleur `i386/cpuexec.S` + `i386/cpuops.S` + `i386/asmops.h` + `i386/asmaddr.h` (les fichiers C++ `cpuexec.cpp` / `cpuops.cpp` ne sont pas linkés dans cette configuration).

- **Table `MemorySpeed[]`** (`memmap.cpp`) :
  - Zones `$2000–$5FFF` en banques `$00–$3F` et `$80–$BF` : `ONE_CYCLE` (6).
  - ROM haute `$80–$FF` (`$8000–$FFFF` et `$C0–$FF:$0000–$7FFF`) : `FastROMSpeed` (6 si `$420D` bit 0 est armé, sinon 8).
  - Tout le reste (WRAM, miroirs, ROM lente, anciens ports manette) : `SLOW_ONE_CYCLE` (8).
- **`CPU.MemSpeed`** : copié depuis `MemorySpeed[]` lors de `S9xSetPCBase` et facturé comme unité de fetch d'opcode et d'opérandes.
- **Coûts internes d'instructions** : plusieurs instructions ajoutent des constantes `$6` / `$12` (`ONE_CYCLE` / `TWO_CYCLES`) codées en dur dans les macros ASM (décalages, incréments, transferts, pile, immédiats 16 bits) ; `m0boy/targets/snes/runtime/snes_cpu.c` les réplique via les tables `s9x_ms[]` et `s9x_c6[]` lorsque `s9x_idle_skip` est actif (et désactive le recompilateur natif en profil `snes9x` pour conserver cette facturation exacte).

---

## 4. Détection d'attente CPU (`CPU_SHUTDOWN`)

Activée par défaut (`Settings.Shutdown = TRUE`, `i386/asmops.h:CPUShutdown`) :

- **Marquage** : toute lecture en RAM (WRAM `$7E–$7F`, miroir `$0000–$1FFF` en banques `$00–$3F`/`$80–$BF`, SRAM `$6000–$7FFF`) enregistre `WaitAddress = PCAtOpcodeStart`.
- **Effacement** : les instructions `INC`/`DEC` (registre ou mémoire) remettent `WaitAddress = 0`. En revanche, **`PLY` (et les autres `PL*`) ne remettent pas `WaitAddress` à zéro**.
- **Compteur de garde** : `WaitCounter` est incrémenté à chaque événement HBlank (`HBLANK_START` et `HBLANK_END`). Lorsqu'un branchement conditionnel pris (`BEQ`, `BNE`, `BMI`, `BPL`, `BCC`, `BCS`, `BVC`, `BVS`) saute exactement sur `WaitAddress` :
  - si `WaitCounter > 0`, il est ramené à `1` (s'il était `>= 2`) puis décrémenté ;
  - si `WaitCounter == 0` et qu'aucun `NMI_FLAG` ni `IRQ_PENDING_FLAG` n'est levé, `WaitAddress` passe à `0` et `CPU.Cycles` saute directement à `CPU.NextEvent` (`slice_end`), en exécutant l'APU jusqu'à ce point.
- **Faux positif matériel exploité par le jeu** : une boucle `PLY; BEQ -3` (comme le dépilement de la table de zéros en `$83:C6F6` à la trame 2891 d'*Illusion of Gaia*) déclenche `CPUShutdown` toutes les 2 itérations par demi-ligne (4 mots par scanline -> 63 scanlines pour 256 zéros au lieu de 8 sans saut). En mode pas-à-pas (`single_step`), `snes_run` doit compléter `machine.cpu.cycles = machine.slice_end` dès que `machine.smp_idle` est levé (`m0boy/targets/snes/runtime/snes.c`).
- **Curiosité du code ASM i386** : `i386/asmops.h:893` contient un typo historique `jp .NoCPUShutdown` (saut si parité paire de `WaitCounter - 2`) au lieu de `jmp`, ce qui peut faire tomber `WaitCounter` directement de `>= 2` à `0` en une passe lorsque la parité est impaire.

---

## 5. Report du dispatch NMI (`NMITriggerPoint`)

- **Armement** : Snes9x 1.43 arme le NMI au `HBLANK_END` de la ligne 224 (`V_Counter == PPU.ScreenHeight + FIRST_VISIBLE_LINE` après incrément, soit ligne 225) avec `CPU.NMICycleCount = CPU.NMITriggerPoint` (`4` par défaut, `memmap.cpp` / `cpuexec.S`).
- **Décompte** : `S9xMainLoop` décrémente `NMICycleCount` à chaque itération d'instruction ; le NMI ne part donc pas immédiatement, mais après la deuxième lecture de `$4210` qui observe le bit 7 dans une boucle d'attente classique.
- **Réplication** (`snes.c`, `snes_cpu.c`) : le profil `snes9x` arme `nmi_delay = 3` au hblank de la ligne 224 et le ré-ancre à `2` sur la première lecture `$4210` (ou écriture `$4200`) qui observe le drapeau, stabilisant le motif d'empilement des registres sur la pile.

---

## 6. DMA général en bloc (`S9xDoDMA`)

- Contrairement au matériel qui arbitre le bus octet par octet contre les événements de ligne, Snes9x 1.43 exécute **tout le canal DMA immédiatement** lors de l'écriture `$420B` (`dma.cpp:S9xDoDMA`) et facture en une fois `CPU.Cycles += SLOW_ONE_CYCLE * (count + 1)` (`8 × (count + 1)` cycles maîtres), puis rattrape les HBlanks dépassés (`while (CPU.Cycles > CPU.NextEvent) S9xDoHBlankProcessing()`).
- Dans `m0boy`, `machine.mdma_bulk` active ce mode en profil `snes9x` (`snes_ppu.c`, `snes.c`), facturant directement sur `machine.cpu.cycles` au lieu de découper par tranche via `dma_stolen`.

---

## 7. S-SMP / SPC700, timers WIP et hacks par jeu

### 7.1 Hacks de vitesse APU par jeu (`memmap.cpp`, `S9xLoadROM`)

Snes9x 1.43 cadence le SPC700 en facturant `S9xAPUCycles[op] = len * IAPU.OneCycle` cycles maîtres par instruction dans `APU_EXECUTE` (`while (APU.Cycles <= CPU.Cycles)`).

- Par défaut : **`IAPU.OneCycle = 21`** (~1,024 MHz, cadence matérielle).
- **Patch dédié *Illusion of Gaia* / *Gaia Gensouki*** : lorsque l'en-tête étendu porte `ROMId = "JG"` (`$FFB2` en HiROM / `$7FB2` en LoROM, ou titre `"ILLUSION OF GAIA "` / `"GAIA GENSOUKI 1 "`), `memmap.cpp:3948` abaisse **`IAPU.OneCycle = 13`** (~1,65 MHz, soit ~1,62× plus rapide). Tout le téléversement audio au boot et les handshakes ultérieurs dépendent de ce facteur (`machine.s9x_apu_onecycle = 13` dans `m0boy/targets/snes/runtime/snes.c` et `machine.spc_clock_hz = 21477272 / 13` dans `src/mach/snes_machine.c`).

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

### 7.4 Détection d'attente APU (`SPC700_SHUTDOWN`)

- Toute lecture SPC700 d'un port `$F4–$F7` ou d'un compteur timer `$FD–$FF` décale l'adresse de l'opcode dans une file à deux emplacements (`WaitAddress2 = WaitAddress1; WaitAddress1 = PC`).
- Les 6 branchements conditionnels armés (`BPL`, `BMI`, `BNE`, `BEQ`, `BCC`, `BCS`, mais pas `BVC`/`BVS`) vérifient si la cible correspond à `WaitAddress1` ou `WaitAddress2`. Une fois le compteur de spin épuisé :
  - si le S-CPU exécute (`CPUExecuting == TRUE`), Snes9x gèle l'APU (`APUExecuting = FALSE`) jusqu'au prochain accès `$2140–$2143` ou dépassement de cible timer ;
  - si le S-CPU est en `WAI`, l'APU saute directement ses cycles au `NextEvent`.
- Les instructions `INC`/`DEC` côté SPC700 incrémentent `WaitCounter`.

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
