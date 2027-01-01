# Conventions communes à toutes les plateformes

Relevé du 27 décembre 2026, fait par lecture du code de `memscan` et de `m0boy`, puis vérifié par
l'exécution des tests cités et par des mesures sur fixtures synthétiques. Les cases fausses ou trop
générales trouvées pendant la contre-vérification sont corrigées ci-dessous ; les limites restantes sont
explicitées. Les cellules non mesurées sont marquées comme telles. Les nombres de coût sont des
observations d'outil (`perf stat -e instructions:u`) sur cette machine, pas des mesures matérielles.

## Les conventions

### Échange entre deepeel et la recompilation

1. deepeel exporte sa couverture dans un seul format : `# deepeel <plateforme> coverage v1`.
2. `m0recomp` la lit directement avec le lecteur commun `m0boy/recompiler/include/m0boy/deepeel_cov.h` : ni convertisseur, ni format parallèle.
3. Le programme recompilé écrit ce qu'il a dû interpréter dans ce même format, relisible par `m0recomp` et deepeel.
4. Le code exécuté en RAM est rattaché à ses octets d'origine.

### Recompilation

Elle suit [le modèle fidèle](RECOMPILATION-MODELE-SATURN.fr.md), puis [le portage natif](RECOMPILATION-PORTAGE.fr.md) :

1. traduction par régions, registres en variables C, drapeaux calculés seulement s'ils sont lus ;
2. temps compté jusqu'au prochain évènement, boucles d'attente sautées ;
3. interpréteur conservé derrière une option comme oracle, mêmes empreintes d'images et d'état ;
4. un seul traducteur par processeur, partagé entre les plateformes ;
5. coût mesuré en instructions hôte par instruction invitée, consigné.

## Conformité par plateforme

Six points, chacun prouvé par un test ou justifié. Saturn, GBA et GP32 sont suivis à part.

- (a) `m0recomp` lit directement la couverture v1 de deepeel ;
- (b) le programme recompilé restitue en v1 ce qu'il a interprété ;
- (c) traduction par régions, mêmes empreintes que l'interpréteur gardé en option ;
- (d) un traducteur par processeur ;
- (e) instructions hôte par instruction invitée mesurées et consignées ;
- (f) `m0recomp` ne fait aucune analyse statique.

`cov_loop_<p>` (deepeel, `tests/cov_loop.py`) prouve (a), (b) et (f) sur une fixture synthétique : exploration
deepeel, génération avec une couverture vide (zéro instruction) puis avec une seule tête (exactement une instruction),
projet natif, manques restitués en v1, recompilation sans manque, et mêmes empreintes entre la passe interprétée et la
passe traduite. Les autres noms sont des tests `ctest` de `m0boy`, sauf `bench_<p>` (deepeel).

| Plateforme | (a) (b) (f) | (c) | (d) | (e) instructions hôte / invitée (`bench_<p>`) |
|---|---|---|---|---|
| Game Boy | `cov_loop_gb` | `meta_target_end_to_end`, `gb_port_end_to_end` | `one_translator_per_processor` | `bench_gb` : 12,91 |
| Game Boy Color | `cov_loop_gbc` (cible `pc --cgb`) | `meta_cgb_e2e` | idem | `bench_gbc` : 53,19 (banc CGB dédié) |
| NES | `cov_loop_nes` | `nes_end_to_end`, `nes_port_end_to_end` | idem | `bench_nes` : 8,52 |
| SNES | `cov_loop_snes` | `snes_native_end_to_end`, `snes_recompilation_total`, `snes_port_end_to_end` | idem | `bench_snes` : 60,0 |
| Mega Drive | `cov_loop_md` | `megadrive_m68k_end_to_end`, `megadrive_z80_native`, `md_port_end_to_end`, `m68k_forms_md` | idem | `bench_md` : 30,21 |
| PC Engine (HuCard) | `cov_loop_pce` | `pce_end_to_end`, `pce_port_end_to_end` | idem | `bench_pce` : 21,31 |
| PC Engine CD | `cov_loop_pcecd` | `pce_cd_end_to_end` (disque synthétique, code chargé en RAM CD) | idem | `bench_pcecd` : 14,50 (harnais CPU seul, boucle en RAM CD) |
| SG-1000 | `cov_loop_sg1000` | `sg1000_native_end_to_end`, `sg1000_port_end_to_end` | idem | `bench_sg1000` : 13,45 |
| Master System | `cov_loop_sms` | `sms_port_end_to_end`, `korean150_native_end_to_end` | idem | `bench_sms` : 16,24 |
| Game Gear | `cov_loop_gg` | `gg_native_end_to_end`, `gg_port_end_to_end` | idem | `bench_gg` : 16,24 |
| MSX | `cov_loop_msx` | `msx_native_end_to_end`, `msx_port_end_to_end` | idem | `bench_msx` : 17,25 |
| Neo Geo | `cov_loop_neogeo` | `ng_port_end_to_end`, `m68k_forms_ng`, `neogeo_native_parity` | idem | `bench_neogeo68k` : 21,61 (68000) ; `bench_neogeo` : 21,19 (Z80 son) |
| Neo Geo Pocket | `cov_loop_ngp` | `ngp_end_to_end`, `ngp_port_end_to_end` | idem | `bench_ngp` : 26,35 |
| WonderSwan | `cov_loop_ws` | `wonderswan_end_to_end` | idem | `bench_ws` : 47,32 ; `bench_ws_port` : 26,44 |
| Vectrex | `cov_loop_vectrex` | `vectrex_end_to_end` (ligne d'état, image PPM et son WAV) | idem | `bench_vectrex` : 18,00 |
| DOS (LE) | `cov_loop_dos` (voir ci-dessous) | `dos_end_to_end` | idem | `bench_dos` : 25,46 ; `bench_dos_com` : 228,15 (COM interprété, sans recompilation) |
| Cortex-M0+ META | `cov_loop_meta` | `m0plus_native_end_to_end` | idem | `bench_meta` : 12,11 |
| Cortex-M0+ Pokitto | `cov_loop_pokitto` | `m0plus_native_end_to_end`, `m0plus_random` | idem | `bench_pokitto` : 19,00 |
| PICO-8 | sans objet | `pico8_native_end_to_end` (avec femto8 présent) | sans objet | sans objet |

PICO-8 : la cartouche est du Lua en texte, compilé en entier par `p8c`. Il n'y a ni processeur invité, ni mélange
de code et de données, donc ni couverture, ni analyse statique, ni instruction invitée à compter.

Les coûts `bench_<p>` sont comparés à `tests/bench_reference.json` ; le test échoue si le code traduit coûte 25 % de
plus que la valeur consignée ou autant que l'interpréteur, et il est sauté sans `perf`.

### Limites restantes

- DOS : les programmes MZ et COM ne sont pas recompilés ; les transferts lointains, `IRET`, `HLT` et le x87 restent à
  l'interpréteur. `INT`, `IN`/`OUT` et les chargements de registre de segment sont traduits (m0boy, 27/12).
- Game Boy, GBC : le `state_hash` du harnais resynchronise le TIMA paresseux à `gbr.cyc` et n'inclut pas `gbr.pc`
  (non défini au milieu d'une instruction lors du rappel d'image) ; le build précis et `--interp` donnent le même
  `state_hash` sur `meta_target_end_to_end` et `meta_cgb_e2e`, tandis qu'un build rapide peut différer par les
  drapeaux morts. `cov_loop_gb` et `cov_loop_gbc` (cible `pc --cgb`, fixture CGB-only) comparent aussi `state_hash` sur une boucle simple.
- Neo Geo : l'hôte imprime depuis le 28/12 un `state_hash` (FNV-1a de l'état de la carte, du 68000 et du Z80 son) ; `ng_port_end_to_end` et `cov_loop_neogeo` le comparent à l'interpréteur, avec l'image et le son.
- Cortex-M0+ : le code exécuté en RAM n'est pas traduit.
- PC Engine CD : `pce_cd_end_to_end` vérifie la recompilation sur un disque synthétique (quatre secteurs générés par le test, IPL qui charge le secteur 2 en RAM CD `$80`, aucun BIOS ni jeu) : la couverture v1 du harnais interpréteur porte les offsets de la piste, les adresses CPU et les contextes MPR, le projet précis compile 138 instructions et donne le même `run_hash`, la même image PPM et le même WAV que `--interp`. `bench_pcecd` mesure le coût sur un disque synthétique analogue avec une boucle de calcul en RAM CD et un harnais CPU seul : 14,50 instructions hôte par instruction invitée (interpréteur 58,75). Le runtime m0boy ne porte que ce démarrage IPL et la RAM CD (`$68-$87`) ; la System Card HLE, le SCSI, l'ADPCM et la CDDA restent dans le pont deepeel (`pce_cd_pc`), donc un jeu CD réel qui appelle le BIOS pilote ou lit des secteurs hors du chargement IPL n'est pas recompilé.

## État : la couverture deepeel

| Plateforme | Comment `m0recomp` la reçoit | À faire |
|---|---|---|
| Game Boy, GBC | lecteur commun, têtes `kStart` seules ; marques statiques de deepeel compilées telles quelles ; boucle complète vérifiée par `cov_loop` (gb, gbc) | retours de sous-programme et liens entre régions |
| Neo Geo, Neo Geo Pocket | lecteur commun, têtes `kStart` seules ; Z80 son par le traducteur Z80 commun ; boucle complète vérifiée par `cov_loop` (neogeo, ngp) | retours de sous-programme, liens entre régions, autres modules |
| Master System, Game Gear, SG-1000, MSX | lecteur commun, têtes `kStart` seules ; fermeture deepeel (dont Sega) exportée en v1 ; boucle complète vérifiée par `cov_loop` (sms, gg, sg1000, msx) | retours de sous-programme, liens entre régions |
| Vectrex | format commun v1 écrit par `deepeel vectrex explore`, relu directement par `m0recomp` ; têtes `kStart` seules, aucune expansion de branches ni de vecteurs dans m0recomp ; l'ancien format et l'ancien profil texte sans `kStart` sont refusés | retours de sous-programme, liens entre régions ; boucle complète vérifiée par `cov_loop` (vectrex) ; voir [couverture](platform/vectrex/COUVERTURE.fr.md) |
| Cortex-M0+ (META, Pokitto) | format commun v1 écrit par `deepeel meta explore` et `deepeel pokitto explore`, relu directement par `m0recomp` ; têtes `kStart` seules, plus de balayage de vecteurs, de pointeurs ni de tables ; `test_m0plus_e2e.py` fournit les têtes | code en RAM non traduit ; exceptions de base (NVIC, SysTick, PendSV, WFI) et périphériques des cartes modélisés partiellement, pas exhaustivement ; boucle complète vérifiée par `cov_loop` (meta, pokitto) ; portage natif ; voir [couverture](platform/m0plus/COUVERTURE.fr.md) |
| DOS | format commun v1 écrit par `deepeel dos explore-hle`, clôture statique comprise (drapeaux 4 et 20) ; relu directement par `m0recomp` ; têtes `kStart` seules, aucun repli statique borné | MZ/COM réels, x87 et ports complets ; `test_dos_e2e.py` régénère avec la couverture manquante et compare empreintes/RAM/image ; `cov_loop_dos` exige zéro manque restant et compare au passage `--interp` |
| NES | lue directement au format v1 seulement (l'en-tête v1 est exigé ; aucun profil propre ni profil sans `kStart` n'est accepté), têtes `kStart` seules ; manques en v1 ; boucle complète vérifiée par `cov_loop` (nes) | marques statiques ; retours de sous-programme, liens entre régions |
| PC Engine | lue directement (jetons `@adresse` et `~MPR`, boucle complète sur fixture via `cov_loop` (pce)), têtes `kStart` seules ; traducteur 6502/HuC6280 commun ; disque CD synthétique (`pce_cd_end_to_end`) : chargement IPL en RAM CD, couverture v1 sur offsets de piste, aucune analyse statique | retours de sous-programme, liens entre régions ; System Card HLE, SCSI, ADPCM et CDDA hors du runtime m0boy |
| Mega Drive | lue directement, têtes `kStart` seules ; plus de vecteurs d'exception ni de marche 68000 dans m0recomp ; `desktop` et `pc` partagent le runtime complet et l'émetteur par régions ; les instructions Z80 exécutées en RAM voyagent en v1 avec un jeton `~` (`ram_insn`) et le pilote transmet la v1 telle quelle ; boucle complète vérifiée par `cov_loop` (md, pc + desktop) | portage ; retours de sous-programme, liens entre régions |
| SNES | lue directement (jetons `@adresse` et `~contexte`, boucle complète sur fixture via `cov_loop` (snes)), têtes `kStart` seules ; 65C816 séparé du 6502 (justification ci-dessous) | retours de sous-programme, liens entre régions |
| Saturn | couverture commune v1 des sessions (`coverage.sh2`) et de `deepeel saturn static` (`static.sh2` : code de chaque fichier du disque, pilotes son 68000, programmes du DSP d’effets), lues telles quelles | portage natif et validation sur profils |
| GBA, GP32 | cartes de code deepeel (`# deepeel gba\|gp32 code v1`, écrites par `explore --code`) et émetteur ARMv4T commun ; `cov_loop_gba`, `cov_loop_gp32` prouvent (a), (b), (f) | portage ARM à compléter ; GP32 compile toujours les 40 instructions que son HLE écrit en RAM, et ne prend qu’une carte (les manques y sont fusionnés) |
| WonderSwan | lecteur commun, têtes `kStart` seules ; plus de départ reset ni d'expansion de flot dans `m0recomp` ; portage `--ws-port` : registres constants natifs, DMA et appels C directs ; boucle complète vérifiée par `cov_loop` (ws) | retours de sous-programme, liens entre régions ; étape 5 sans objet (un seul V30MZ) |

La couverture v1 donne la position dans la ROM, pas l’adresse vue par le processeur. Elle se déduit sur les
cartouches à fenêtres fixes (NES NROM et UxROM). Sur les machines Sega et MSX, dont le mapper est libre, deepeel
ajoute depuis la 0.615.0, en fin de ligne, des jetons `@<adresse CPU hexadécimale>`.

Jetons facultatifs d’une ligne de couverture, après les champs existants, répétables, ignorés des anciens
lecteurs : `@<adresse>` (adresse vue par le processeur) et `~<contexte>` (banque, MPR, drapeaux, ou octets
d’une instruction exécutée en RAM Z80). La PC Engine et la SNES les écrivent : `~` porte les huit octets MPR
(16 chiffres hexadécimaux) sur PC Engine et K/DBR/D/M-X-E (10 chiffres) sur SNES. Les manques des programmes
recompilés et le fichier `<nom>.ctx.cov` écrit par deepeel via `M0_COVERAGE` sortent aussi en v1, avec ces
jetons. `--coverage-map` est retiré (erreur explicite) ; en revanche `--coverage` accepte encore une carte PNG
comme conteneur pour Game Boy/META (chunks `deepeel_cov` et `deepeel_rom`, testé par
`test_meta_target_e2e.py`) : les jetons `@` de la v1 nomment déjà les fenêtres CPU, mais la carte PNG n’est
pas supprimée du lecteur.

Les têtes retenues sont les lignes qui portent le drapeau 32 (`kStart`) et qui sont du code (`kExecuted` ou
`kSpeculative`, jamais `kData`) : les marques purement statiques de deepeel (`kSpeculative`) sont donc
compilées comme têtes, et une donnée prouvée (`kData`) n’est jamais compilée. Une couverture sans aucun
`kStart` ne fournit aucune tête.

## État : la recompilation

| Plateforme | État | Manque principal |
|---|---|---|
| Saturn | régions, portage natif commencé | portage |
| Game Boy, NES, PC Engine, SNES | régions | retours de sous-programme, liens entre régions |
| Vectrex | régions 6809, couverture v1, observateurs et registre VIA dans deepeel | retours de sous-programme, liens entre régions |
| Master System, Game Gear, SG-1000, MSX | traducteur Z80 commun | liens avec les autres Z80 |
| Mega Drive | 68000 par régions, Z80 son par le traducteur commun | portage |
| Neo Geo | 68000 par régions, Z80 son par le traducteur Z80 commun (`recompiler/src/system/neogeo/z80_emitter.cpp` appelle `z80tr::translate`), toutes les instructions sont des entrées de reprise et R est accumulé en local dans les régions précises | portage ; retours de sous-programme |
| Neo Geo Pocket | régions TLCS-900H, Z80 son traduit par le traducteur Z80 commun (`z80tr::emit_ram_code`), interpréteur conservé comme oracle | portage ; retours de sous-programme |
| WonderSwan | régions V30MZ, portage commencé (`--ws-port`), 47,32 instructions hôte par instruction invitée sur la boucle de calcul synthétique actuelle (271,02 pour l’interpréteur ; 26,44 pour le portage `--ws-port`), 100,85 avant le 28/12 (blocs et retours locaux) ; le 20,3 antérieur incluait l’attente sautée et ne mesure pas la traduction | portage |
| Cortex-M0+ (META, Pokitto) | chaînes Thumb-1 par pages pour les deux cibles (`m0_native_run` budgété côté Pokitto sur `M0Machine`), chemin gm0 conservé pour le firmware, couverture v1, observateurs et registres des cartes ; exceptions de base (NVIC, SysTick, PendSV, WFI) et périphériques des cartes modélisés partiellement | code en RAM non traduit, périphériques complets des cartes, portage natif |
| DOS | régions x86 plates, ticks locaux, segments plats résolus par région, drapeaux arithmétiques paresseux, repli interpréteur, attentes sautées, couverture v1 par deepeel (LE) | MZ/COM réels, x87 et ports complets, relogements MZ |
| GBA, GP32 | cœur ARMv4T commun et émetteur ARMv4T ; GBA : couverture `# deepeel gba code v1` et portage natif (`test_gba_native.py`) ; GP32 : couverture `# deepeel gp32 code v1` et AOT (`test_gp32_native.py`) | cas limites ARMv4T signalés dans `docs/GBA.fr.md`, portage à compléter, `cov_loop_gba`, `cov_loop_gp32` |

## État : coût mesuré sur fixtures synthétiques

Instructions hôte par instruction invitée, hors boucle d'attente. Relevés du 27 décembre 2026 par
`perf stat -e instructions:u` : observations d'outil sur cette machine (x86_64, GCC), pas mesures
matérielles. Aucun jeu n'est utilisé. La commande unique qui construit les fixtures et mesure chaque
plateforme est :

```sh
SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  python3 memscan/tests/bench_platforms.py --m0recomp build/m0/bin/m0recomp \
  --deepeel build/dp/deepeel --work tmp/bench
```

Le script `memscan/tests/bench_platforms.py` construit deux charges synthétiques qui ne diffèrent que par
un nombre connu d'instructions invitées (ou, quand la plateforme s'y prête, un banc CPU-only), mesure les
deux avec `perf stat -e instructions:u`, retranche le coût fixe de trame, d'affichage, de son et d'attente
par différence, et divise par le delta d'instructions invitées. Les chiffres d'un relevé antérieur qui
n'ont pas été refaits sur fixture synthétique sont retirés du tableau et signalés.

| Plateforme | Code traduit | Interpréteur du même projet | Méthode et fixture |
|---|---:|---:|---|
| Game Boy | 12,91 | 87,46 | GB : fixture synthétique SM83 (HALT + boucle de 9 instructions avec lecture/écriture RAM et CALL/RET, K=128/256, 20 trames), différence K2−K1 |
| Game Boy Color | 53,19 | 158,15 | fixture CGB-only `--cgb` : même boucle mais en banque WRAM 1 (`SVBK=1`), gestionnaire VBlank avec GDMA de 16 octets vers la banque VRAM 1 (`VBK=1`), K=128/256, 20 trames |
| SG-1000 | 13,45 | 78,45 | fixture Z80 synthétique (HALT + boucle de 9 instructions avec RAM et CALL/RET, K=125/250, 20 trames) ; instructions invitées = delta du compteur `interpreted=` de l'interpréteur |
| Master System | 16,24 | 82,13 | même fixture Z80 synthétique, projet et cible Master System |
| Game Gear | 16,24 | 85,46 | même fixture Z80 synthétique, projet et cible Game Gear (fixture isolée, pas un chiffre repris de la SMS) |
| MSX | 17,25 | 80,12 | même fixture Z80 synthétique adaptée à la carte MSX (ROM $4000-$7FFF, vecteur IRQ), 20 trames |
| NES (6502) | 8,52 | 61,11 | `tests/6502_bench.py nes` appelé par `bench_platforms.py` : boucle de calcul CPU-only sans attente, hash d'état identique |
| PC Engine (HuC6280) | 21,31 | 55,44 | `tests/6502_bench.py pce`, même banc synthétique sans attente, traducteur 6502/HuC6280 commun, hash d'état identique |
| Mega Drive (68000) | 30,21 | 273,63 | fixture 68000 synthétique (VBlank STOP + boucle de 10 instructions avec RAM et BSR/RTS, K=64/128, 20 trames), coût fixe de trame annulé |
| SNES (65C816) | 60,0 | 831,68 | banc CPU-only C (2 000 000 cycles), boucle de 10 instructions avec RAM et JSR/RTS, hash d'état identique ; relevé du 28 décembre (appels directs entre régions et tables de division par 6), avant 80,16 / 1006,04 ; l'ancien ~89/~1000 de l'audit 600 trames et le 89→50 de `docs/SNES.fr.md` viennent d'autres programmes/mesures (hôte complet ou SPC700/DSP compris), pas de ce banc |
| Vectrex (6809) | 18,00 | 143,38 | cartouche synthétique (attente T2/IFR + boucle de 10 instructions avec RAM et JSR/RTS, K=32/160, 20 trames), attente VIA sautée, coût fixe de trame annulé |
| Neo Geo (Z80 son) | 21,19 | 104,84 | cartouche synthétique : boucle Z80 de 6 instructions dans le M-ROM moins la cartouche dont le Z80 ne fait que `JP $`, 5 trames ; instructions invitées = compteur `interpreted` de l'interpréteur (73 487) ; chaque instruction est une entrée du répartiteur (reprise après un arrêt précis) et le compteur R est accumulé en local puis replié avant évènement, lecture de R ou retour ; l'ancien 119,6/197,7 comparait deux générateurs Z80, pas le code traduit à l'interpréteur |
| Neo Geo Pocket (TLCS-900H) | 26,35 (couverture deepeel ; 59,32 avant le 27/12, voir le journal NGP) | 301,44 | `tests/ngp_stress.py bench loops` moins `HALT` idle, 60 trames, delta `executed=`, hash identique |
| WonderSwan (V30MZ) | 47,32 (100,65 avant le 28/12) | 271,02 | fixture V30MZ synthétique (HLT VBlank + boucle de 9 instructions avec RAM et CALL/RET, K=64/128, 20 trames) ; le 20,3/259 antérieur mesurait une fixture terminée sur `jmp $`, attente sautée, et ne mesure pas la traduction ; `bench_ws_port` mesure le portage à 26,44 sur la même fixture |
| DOS (x86 plat) | 25,46 | 335,29 | fixture LE synthétique `loop_count` 500 000/1 000 000 (boucle de 6 instructions), différence entre les deux charges ; couverture produite par `deepeel dos explore-hle` ; ticks locaux, segments plats résolus par région et drapeaux arithmétiques paresseux (matérialisés aux sauts conditionnels, helpers et sortie) ; l'ancien 86,3/354,0 divisait un total incluant le coût fixe de démarrage, autre méthode ; `bench_dos_com` mesure le COM réel traduit à 29,46 (interpréteur du même hôte 322,77 ; 228,15 avec l’hôte interprété de deepeel) |
| Cortex-M0+ META | 12,11 | 229,33 | fixture Thumb-1 synthétique (boucle de 9 instructions : 2 lectures RAM, 1 écriture, arithmétique, BNE), K=100 000/200 000, arrêt par encodage réservé ; hash et cycles identiques natif/interpréteur ; compilation `-O2` comme les projets générés m0boy |
| Cortex-M0+ Pokitto | 19,00 | 206,00 | même fixture Thumb-1 et même boucle, hôte généré `m0_native_pc` en chaînes par pages (`--interp` comme oracle), K=100 000/200 000, sans LTO (relevé du 28 décembre ; 18,67/200,67 avec le LTO par défaut du script) ; avant le 28 décembre : 107,22/198,78 mesuré avec LTO |
| Saturn (SH-2) | 103,83 | 351,69 | fixture SH-2 synthétique (boucle de 9 instructions : ALU, `BRA` et `NOP` de délai) émise par `saturn_emit_code` et liée au runtime Saturn du build m0boy ; 100 000/200 000 instructions, hash d'état identique ; l'ancien 55 venait d'une observation HLE sur Burning Rangers (jeu), hors règle et non comparable |
| GP32 (ARMv4T) | 33,27 | 453 | `bench_gp32` : boucle ARM synthétique de 9 instructions (SDRAM), différence entre 2 M et 6 M pas |
| GBA (ARMv4T) | 32,23 | 393 | `bench_gba` : même boucle (WRAM) avec arrêt au VBlank, différence entre 64 et 128 tours |

## L’analyse statique par plateforme

Règle : toute l’analyse statique vit dans `deepeel`, `m0recomp` n’en fait aucune. Deux mécanismes communs :
la **fermeture** du noyau (`core_closure.c`) suit les branches, appels et tables de sauts depuis les transferts
*exécutés* ; les **vecteurs semés** lancent une exploration forcée depuis les vecteurs matériels, même jamais pris.
Relevé de lecture du code (27 décembre 2026) ; « essai » dit ce qui a été vérifié ce jour-là.

| Plateforme (processeur) | Fermeture | Vecteurs semés | Au-delà | Ce qui manque |
|---|---|---|---|---|
| Saturn (SH-2) | oui | non | `saturn static` : tous les fichiers du disque (essai : disque synthétique et NiGHTS) | code hors des fichiers ; SCU DSP |
| Saturn (68000 son, DSP d’effets) | — | vecteurs 1-63 du pilote | `saturn static` (essai : disque synthétique et NiGHTS) | code chargé hors d’un fichier pilote |
| Game Boy, GBC (SM83) | oui | reset, interruptions | — | — |
| NES (6502) | oui | reset, NMI, IRQ | — | — |
| PC Engine HuCard (HuC6280) | oui | reset, interruptions | — | — |
| PC Engine CD | oui | reset, interruptions | — | analyse des fichiers du disque |
| SNES (65C816) | oui | vecteurs natifs et émulation | — | M/X des gestionnaires natifs inconnus (1 jusqu’au REP/SEP) |
| Mega Drive (68000) | oui | vecteurs 2-63 | — | analyse du Z80 son chargé en RAM |
| Neo Geo (68000 ; Z80 son) | oui | 68000 et Z80 son (RST, IM1, NMI) | marche directe de M1/SM1 sous $8000 | banques du Z80 son au-delà de $8000 (inconnues statiquement) |
| Neo Geo Pocket (TLCS-900 ; Z80) | oui | TLCS-900 | marche directe de la RAM son écrite par le jeu | envoi par micro-DMA non vu |
| Master System, Game Gear, SG-1000, MSX (Z80) | oui, plus la fermeture Sega | vecteurs Z80 par défaut (SMS, GG, SG) ; MSX : en-tête `AB` | entrées `--entry` (remplacent les vecteurs) | vecteurs RST du BIOS MSX non semés |
| WonderSwan (V30MZ) | oui | oui | — | — |
| GBA (ARM7TDMI) | oui | oui | — | export des marques statiques dans la carte de code non vérifié |
| GP32 (ARM920T) | oui | oui | — | idem GBA |
| Vectrex (6809) | oui | vecteurs du BIOS et entrée de cartouche | — | — |
| Cortex-M0+ (META, Pokitto) | oui | table des vecteurs 1-47 (0.618.0, essai sur fixture) | — | tables `mov pc` et balayage des pointeurs impairs vers un `push {…, lr}` |
| DOS (x86) | oui (LE, HLE ; MZ/COM par la vue machine) | point d’entrée LE | — | — |
| PICO-8 (Lua) | sans objet | sans objet | tout le Lua est compilé | — |

Retiré de `m0recomp` le 27 décembre (`77c80d19`, `ee577d27`, `462ecb86`), alors sans équivalent complet dans
`deepeel` : les tables de sauts et le balayage de pointeurs du Cortex-M0+, les vecteurs 6809 autres que
reset. Depuis la 0.628.0, ces tables, ces balayages et ces vecteurs sont repris par `deepeel` (tableau ci-dessus).

## Audit du 27 décembre 2026 : analyse statique, traducteurs et parité

### Point (6) — aucune analyse statique dans `m0recomp`

La découverte de code vit dans `deepeel`. Le noyau exporte désormais le drapeau 32 (`kStart`)
pour les têtes de la fermeture statique, des preuves statiques et du désassemblage spéculatif
(`DpCoreResult.starts`, `core_closure.c`) ; la fermeture Sega le fait aussi. `m0recomp` ne lit
que ces têtes :

- `deepeel_cov.h` : `each_cov_head` ne retient que les lignes portant `kStart` ; une
  couverture sans aucun `kStart` ne fournit plus aucune tête (l'ancien repli ligne à ligne a
  été retiré de `deepeel_cov.h` et des lecteurs dupliqués — `meta_emitter.cpp`,
  `megadrive/generator.cpp`, `neogeo/generator.cpp`, `ngp/generator.cpp`,
  `sg1000/generator.cpp` —, les producteurs écrivant tous `kStart`) ;
- Game Boy : `load_coverage` ne décode plus chaque octet d'une marque statique ;
- Z80 : suppression de la marche depuis `roots()`/`seeds()`, du filtre de padding et des
  entrées devinées dans `translate.cpp` ;
- 68000 : `select()` décode seulement les graines du profil ; plus de marche par branche, plus
  de retour ni de vecteurs d'exception ajoutés par le générateur Mega Drive, plus de graines
  de vecteurs dans `saturn_sound.h` ;
- Vectrex : `select()` ne suit plus les branches, ne balaye plus les vecteurs BIOS ni
  l'en-tête de cartouche ;
- DOS : suppression de `walk()` et du repli statique borné ; seules les lignes `kStart` sont
  émises ;
- WonderSwan : suppression de la marche depuis le pied de page reset et des octets exécutés
  non-têtes ;
- Cortex-M0+ : suppression du balayage des vecteurs, des mots impairs pointant vers un
  prologue, des tables de saut et de la marche récursive ;
- Mega Drive : le profil compact est retiré de la génération ; tous les modes passent par
  l'émetteur 68000 commun par régions, seules les têtes `kStart` sont traduites.
- SNES : le runtime ne signale plus comme manques les instructions déjà couvertes qu'il
  interprète aux frontières d'évènements (`snes_cpu.c`) ;
- Neo Geo : `read_starts` exige `kStart` sur les profils modernes ;
- Saturn : `m0recomp` n’explore pas le disque ; l’analyse statique, d’abord supprimée par erreur, vit dans
  `deepeel saturn static` (0.618.0, voir plus bas) ; `dp_saturn_write_sh2()` écrit la
  couverture commune v1 (`@PC`, seize octets dans deux jetons `~`) que `saturn_code.h` et
  `saturn_port.h` relisent directement ;
- GBA, GP32 : seules les cartes de code `# deepeel <gba|gp32> code v1` sont lues par
  l'émetteur ARMv4T commun ; aucune découverte de code dans `m0recomp` ;
- `--coverage-map` est retiré (erreur explicite) ; en revanche `--coverage` lit encore une
  carte PNG pour Game Boy/META via ses chunks `deepeel_cov` (couverture v1, donc têtes
  `kStart` seulement) et `deepeel_rom` (profil de lectures), comportement couvert par
  `test_meta_target_e2e.py`. L'affirmation « la carte PNG n'est plus une source de têtes »
  était donc fausse : seule l'option `--coverage-map` a disparu.

Les tests qui prouvent aujourd'hui ce point sont `cov_loop_<p>`, dans le tableau « Conformité par plateforme ».

### Point (4) — un seul traducteur par processeur

| Processeur | Traducteur unique | Plateformes |
|---|---|---|
| SM83 | `recompiler/src/codegen/meta_emitter.cpp` | Game Boy, GBC |
| Z80 | `recompiler/src/cpu/z80/translate.cpp` (+ `ram_code.cpp`) | SG-1000, Master System, Game Gear, MSX, Z80 son Neo Geo, Z80 son NGP |
| 6502 / HuC6280 | `recompiler/src/cpu/m6502/translator.cpp` | NES, PC Engine |
| 6809 | `recompiler/src/system/vectrex/emitter.cpp` | Vectrex |
| 68000 | `recompiler/src/cpu/m68k/emitter.cpp` | Mega Drive, Neo Geo, 68000 sonore Saturn |
| 65C816 | `recompiler/src/system/snes/emitter.cpp` | SNES |
| TLCS-900H | `recompiler/src/system/ngp/emitter.cpp` | Neo Geo Pocket |
| V30MZ | `recompiler/src/system/wonderswan/emitter.cpp` (décodeur x86 commun) | WonderSwan |
| x86 32 bits plat | `recompiler/src/system/dos/emitter.cpp` (décodeur x86 commun) | DOS |
| SH-2 | `recompiler/src/saturn_code.h` (fidèle) et `saturn_port.h` (portage), même décodeur `sh2.c` | Saturn (deux cœurs) |
| ARMv4T | `recompiler/src/cpu/armv4t/emitter.h` + `regions.h` | GBA, GP32 |
| Cortex-M0+ | `recompiler/src/system/m0plus/generator.cpp` | META, Pokitto |
| Lua (PICO-8) | `recompiler/src/system/pico8/p8c.c` | PICO-8 |

Justifications écrites : le 65C816 reste hors du traducteur 6502/HuC6280 commun (largeur
d'accumulateur/index, modes 24 bits, changement de banque et échéance par accès : voir
`docs/SNES.fr.md`) ; la Saturn garde deux sorties (modèle fidèle et portage) sur le même
décodeur SH-2, ce sont les deux modèles exigés et non deux traducteurs concurrents ; V30MZ et
x86 32 bits partagent le décodeur `cpu/x86/decoder.cpp` mais sont deux processeurs distincts
(modes 16 bits réels et 32 bits plats) avec un émetteur chacun. PICO-8 est hors du périmètre
`deepeel`/`m0recomp` de ce tableau : sa cartouche est du Lua compilé en C par `p8c`, sans
couverture de ROM ni second interpréteur du même projet.

### Point (3) — tests d'empreintes code traduit / interpréteur

| Plateforme | Test d'empreintes |
|---|---|
| Game Boy, GBC | `tests/test_meta_target_e2e.py`, `test_meta_cgb_e2e.py`, `test_meta_rtc_e2e.py`, `test_meta_stat_e2e.py` : `run_hash` (et WRAM) précis et rapide = `--interp` ; `state_hash` précis = `--interp` (`meta_target_end_to_end`, `meta_cgb_e2e`) |
| SG-1000, Master System, Game Gear | `tests/test_sg1000_e2e.py`, `test_gg_e2e.py`, `test_korean150_e2e.py` : `run_hash` et image/son = `--interp` |
| MSX | `tests/test_msx_e2e.py` : `run_hash`, image et son = `--interp` |
| NES | `tests/test_nes_e2e.py` : `run_hash` (NROM et UROM) = `--interp` ; `tests/6502_bench.py nes` : hash d'état |
| PC Engine | `tests/test_pce_e2e.py` : `run_hash` = `--interp` ; `tests/6502_bench.py pce` : hash d'état ; `tests/test_pce_cd_e2e.py` : `run_hash`, image PPM et WAV du disque CD synthétique = `--interp` |
| Vectrex | `tests/test_vectrex_e2e.py` : ligne d'état (`run_hash`, registres, hash RAM), image PPM et son WAV = `--interp`, sur le programme de dessin et les huit graines aléatoires ; ne teste pas le retour des manques ; `cov_loop_vectrex` compare aussi `image_hash` et `audio_hash` |
| Mega Drive | `tests/test_megadrive_e2e.py` : `run_hash`, `image_hash`, `audio_hash` ; `tests/test_md_z80.py` : trois empreintes |
| SNES | `tests/test_snes_e2e.py` : sorties stables (`run_hash` et `cycles` masqués) = `--interp`, capture PPM attendue (fond rouge) ; `tests/test_snes_recomp.py` : `snes_t` complet comparé pour 256 opcodes × 8 contextes (2 048 cas, 0 échec) |
| Neo Geo | `tests/m68k_forms_ng` (`m68k_forms_test.c` avec `FORMS_NEOGEO`) : état, RAM, cycles et accès comparés à l'interpréteur ; Z80 son : `state_hash` du hôte (carte, 68000, Z80) comparé à `--interp` par `cov_loop_neogeo`, `neogeo_z80_random` (code Z80 aléatoire, profils complet et aminci) et `ng_port_end_to_end` ; hash d'état `eb9cbce5da11caff` sur l'ancienne fixture (`docs/NEOGEO.fr.md`) |
| Neo Geo Pocket | `tests/test_ngp_e2e.py` : `run_hash` natif = oracle = `ngp_host` |
| WonderSwan | `tests/test_ws_e2e.py` : `run_hash` et `state_hash` natifs = interpréteur, + image et RAM |
| DOS | `tests/test_dos_e2e.py` : `run_hash`, `state_hash`, image et RAM = interpréteur ; régénère avec `M0_COVERAGE` et compare ; `cov_loop_dos` exige zéro manque restant et compare au passage `--interp` ; `tests/test_dos_random.py` : code x86 aléatoire, 6 graines et 9 budgets de pas (arrêts en pleine boucle), empreintes et RAM identiques à `--interp` |
| Cortex-M0+ META | `tests/test_m0plus_e2e.py` : `m0_headless` natif = `--interp`, fenêtre commune aux mêmes empreintes |
| Cortex-M0+ Pokitto | `tests/test_m0plus_e2e.py` : carte commune, `run_hash` AOT = `--interp` avec IRQ, banques, GPIO et entrées ; `m0_board_test` (gm0) pour la visionneuse ; `tests/test_m0plus_random.py` : code Thumb-1 aléatoire, couverture complète et amincie, natif = interpréteur (`run_hash`, cycles, PC, faute) |
| Saturn | `tests/saturn_code_test.c` : état complet SH-2 (mémoire, registres, temps) = interpréteur sur fixture ; `tests/saturn_sound_test.c` : état 68000 = interpréteur |
| GBA | `tests/test_gba_native.py` : ligne d'état (`steps`, `state=`, hashes d'images et de son) native = interprété, y compris carte trouée et BIOS ; pas de capture PPM comparée |
| GP32 | `tests/test_gp32_native.py` : `state=` natif = interpréteur ; l'image PPM embarquée est comparée à l'image externe, pas au rendu interpréteur ; `gp32_aot_exits.c` vérifie les sorties AOT |

La boucle complète `cov_loop_<p>` vérifie en plus, pour les dix-huit suites hors Saturn, GBA et GP32 (la PC Engine
HuCard et la PC Engine CD comptent deux fixtures), que la passe interprétée et la passe traduite gardent les mêmes
empreintes.

## Ordre

1. Lecture directe de la couverture partout : peu coûteux, et toute la suite en profite.
2. Retour des manques dans le même format.
3. Recompilation des plateformes en retard : faites pour Neo Geo Pocket, DOS et le Z80 de la Neo Geo ; il reste les portages natifs et les cas limites ARMv4T.
4. Portage natif.

## Restes Saturn sortis de l'objectif en cours

Workers de couverture sous 10 images par seconde (environ 7,5 à 8,5 sur WipEout), textures sur GPU, chargement de
packs, anticrénelage, et les points 10 à 12 de [PLAN-VDP-MODERNE](platform/saturn/PLAN-VDP-MODERNE.fr.md).
