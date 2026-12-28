# Conformité des plateformes hors Saturn, GBA et GP32

Relevé du 28 décembre 2026, par lecture du code de `m0boy` et de `memscan` et des scripts de test
déclarés dans les `CMakeLists.txt`. Seul contrôle rejoué : `python3 m0boy/tests/test_one_translator.py`
(`one translator per processor: 10 processors checked`, code de sortie 0) ; les autres tests CTest sont
cités d'après leur déclaration et leur source, sans reconstruction complète dans ce relevé.

Convention de statut :

- **conforme** : le code remplit le point et un CTest cité le vérifie ;
- **non conforme** : le code ou un mode du générateur contredit le point ;
- **non vérifié** : le code paraît conforme, mais aucun CTest ne vérifie le point (ou seulement une
  partie) — « conforme » sans test ;
- **impossible** : la raison est technique et écrite dans la preuve (ce n'est pas « pas encore fait »).

Les points sont ceux de [CONVENTIONS-PLATEFORMES](CONVENTIONS-PLATEFORMES.fr.md) :
(a) lecture directe de la couverture v1 de deepeel par `m0recomp` ;
(b) restitution par le programme recompilé des instructions interprétées en v1 ;
(c) traduction par régions et mêmes empreintes que l'interpréteur gardé en option ;
(d) un traducteur par processeur ;
(e) instructions hôte par instruction invitée consignées ;
(f) analyse statique dans deepeel (aucune découverte de code dans `m0recomp`).

## Tableau

| Plateforme | (a) | (b) | (c) | (d) | (e) | (f) |
|---|---|---|---|---|---|---|
| Game Boy | conforme — `cov_loop_gb` | conforme — `cov_loop_gb` | non vérifié — `meta_target_end_to_end`, `gb_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_gb` (12,91) | non conforme — `cov_loop_gb` (chemin v1 seul) |
| Game Boy Color | conforme — `cov_loop_gbc` | conforme — `cov_loop_gbc` | non vérifié — `meta_cgb_e2e` | conforme — `one_translator_per_processor` | conforme — `bench_gbc` (12,91 ; banc commun GB) | non conforme — `cov_loop_gbc` (chemin v1 seul) |
| NES | conforme — `cov_loop_nes` | conforme — `cov_loop_nes` | conforme — `nes_end_to_end`, `nes_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_nes` (8,52) | conforme — `cov_loop_nes` |
| SNES | conforme — `cov_loop_snes` | conforme — `cov_loop_snes` | conforme — `snes_native_end_to_end`, `snes_recompilation_total`, `snes_port_end_to_end`, `snes_audio` | conforme — `one_translator_per_processor` | conforme — `bench_snes` (60,0) | conforme — `cov_loop_snes` |
| Mega Drive | conforme — `cov_loop_md` (pc) | non conforme — `cov_loop_md` (pc seul) | non conforme — `megadrive_m68k_end_to_end`, `md_port_end_to_end`, `m68k_forms_md` | non conforme — `one_translator_per_processor` (ne voit pas le doublon) | conforme — `bench_md` (30,21) | conforme — `cov_loop_md` (pc ; compact par lecture) |
| PC Engine (HuCard) | conforme — `cov_loop_pce` | conforme — `cov_loop_pce` | conforme — `pce_end_to_end`, `pce_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_pce` (21,31) | conforme — `cov_loop_pce` |
| PC Engine CD | conforme — `cov_loop_pcecd` | conforme — `cov_loop_pcecd` | conforme — `pce_cd_end_to_end` | conforme — `one_translator_per_processor` | non conforme — aucun `bench_pcecd` | conforme — `cov_loop_pcecd` |
| SG-1000 | conforme — `cov_loop_sg1000` | conforme — `cov_loop_sg1000` | conforme — `sg1000_native_end_to_end`, `sg1000_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_sg1000` (13,45) | conforme — `cov_loop_sg1000` |
| Master System | conforme — `cov_loop_sms`, `cov_loop_sms_bank` | conforme — `cov_loop_sms` | conforme — `gg_native_end_to_end` (boucle SMS), `sms_port_end_to_end`, `korean150_native_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_sms` (16,24) | conforme — `cov_loop_sms` |
| Game Gear | conforme — `cov_loop_gg` | conforme — `cov_loop_gg` | conforme — `gg_native_end_to_end`, `gg_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_gg` (16,24) | conforme — `cov_loop_gg` |
| MSX | conforme — `cov_loop_msx` | conforme — `cov_loop_msx` | conforme — `msx_native_end_to_end`, `msx_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_msx` (17,25) | conforme — `cov_loop_msx` |
| Neo Geo | conforme — `cov_loop_neogeo` | conforme — `cov_loop_neogeo` | conforme — `ng_port_end_to_end`, `m68k_forms_ng`, `neogeo_native_parity` | conforme — `one_translator_per_processor` (réserve : doublon 68000 côté Mega Drive) | conforme — `bench_neogeo` (21,19), `bench_neogeo68k` (21,61) | conforme — `cov_loop_neogeo` |
| Neo Geo Pocket | conforme — `cov_loop_ngp` | conforme — `cov_loop_ngp` | conforme — `ngp_end_to_end`, `ngp_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_ngp` (26,35) | conforme — `cov_loop_ngp` |
| WonderSwan | conforme — `cov_loop_ws` | conforme — `cov_loop_ws` | conforme — `wonderswan_end_to_end`, `wonderswan_random` | conforme — `one_translator_per_processor` | conforme — `bench_ws` (47,32), `bench_ws_port` (47,32) | conforme — `cov_loop_ws` |
| Vectrex | conforme — `cov_loop_vectrex` | conforme — `cov_loop_vectrex` | conforme — `vectrex_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_vectrex` (18,0) | conforme — `cov_loop_vectrex` |
| DOS (LE) | conforme — `cov_loop_dos` | conforme — `cov_loop_dos`, `dos_end_to_end` | conforme — `dos_end_to_end`, `dos_random` | conforme — `one_translator_per_processor` | conforme — `bench_dos` (19,29 ; `bench_dos_com` hors recompilation) | conforme — `cov_loop_dos`, `dos_end_to_end` |
| Cortex-M0+ META | conforme — `cov_loop_meta` | conforme — `cov_loop_meta` | conforme — `m0plus_native_end_to_end`, `m0plus_random` | conforme — `one_translator_per_processor` | conforme — `bench_meta` (12,11) | conforme — `cov_loop_meta` |
| Cortex-M0+ Pokitto | conforme — `cov_loop_pokitto` | conforme — `cov_loop_pokitto` | conforme — `m0plus_native_end_to_end`, `m0plus_random` | conforme — `one_translator_per_processor` | conforme — `bench_pokitto` (19,0) | conforme — `cov_loop_pokitto` |
| PICO-8 | impossible — aucun CTest | impossible — aucun CTest | non conforme — `pico8_native_end_to_end` (conditionnel, absent ici) | non vérifié — `pico8_native_end_to_end` (absent), `one_translator_per_processor` ne couvre pas p8c | impossible — aucun CTest | impossible — aucun CTest |

Les valeurs entre parenthèses sont celles de `memscan/tests/bench_reference.json` ; elles diffèrent pour
SNES (60,0 au lieu de 59,43 dans CONVENTIONS) et WonderSwan (47,32 au lieu de 44,44).

## Preuves

### Dispositif commun des tests

- Lecteurs de couverture : `m0boy/recompiler/include/m0boy/deepeel_cov.h:45-61` (champs, jetons `@` et `~`),
  `:71-73` (en-tête v1), `:78-88` (instruction Z80 en RAM), `:94-98` (têtes `kStart` seules).
- Écriture des manques en v1 : `m0boy/targets/common/runtime/m0_partial_cov.h:241-267`
  (`m0_cov_add_v1_fields` / `m0_cov_add_v1`), `:273-282` (ligne Z80 RAM), `:213-227` (ligne et `# rom`).
  Relecture par deepeel : `memscan/src/explore/auto.c:612-638` (`eat_partial_file`, lignes `# rom`).
- `cov_loop_<p>` : déclaré pour `gb gbc nes snes md pce pcecd sg1000 sms sms_bank gg msx neogeo ngp ws
  vectrex dos meta pokitto` dans `memscan/tests/CMakeLists.txt:1160-1164` ; script
  `memscan/tests/cov_loop.py:138-157` (au plus les têtes listées), `:386-438` (couverture deepeel,
  fichier de manques v1, reconstruction avec les manques, zéro manque restant, empreintes comparées).
  Limite : `head_limit` n'exige pas `count == 1` pour une tête (`cov_loop.py:150-157`) ; il compare
  deux constructions natives (première partiellement traduite, seconde traduite), pas `--interp`.
- `bench_<p>` : déclaré pour `gb gbc nes snes md pce sg1000 sms gg msx neogeo neogeo68k ngp ws ws_port
  vectrex dos dos_com meta pokitto` dans `memscan/tests/CMakeLists.txt:1182-1189` ; mesure par
  `perf stat -e instructions:u` (`memscan/tests/bench_platforms.py:45-55`), comparaison à
  `bench_reference.json` (`:1758-1798`) ; sauté si `perf` échoue (`:1759-1762`).
- `one_translator_per_processor` : déclaré dans `m0boy/CMakeLists.txt:936-937` ; liste des
  processeurs dans `m0boy/tests/test_one_translator.py:14-36` ; contrôle des appels aux traducteurs
  `:43-59`.

### Game Boy

- (a) `m0boy/recompiler/src/codegen/meta_emitter.cpp:505-520` lit le texte v1 (ou le chunk
  `deepeel_cov` d'une carte PNG, `m0boy/recompiler/src/codegen/deepeel_png.cpp:84-94`), exige
  l'en-tête (`meta_emitter.cpp:510-512`) et ne retient que les lignes `kStart`
  (`:536-540`). Test : `cov_loop_gb` ; le PNG est aussi couvert par
  `m0boy/tests/test_meta_target_e2e.py:457-464`.
- (b) `m0boy/targets/meta/runtime/gbl_cpu.c:431-456` écrit l'en-tête `# deepeel gb coverage v1` et
  chaque instruction interprétée par `m0_cov_add_v1_fields` (bank, offset, flags 1|32|2, hits, `@pc`,
  `~bank`). Test : `cov_loop_gb` (`cov_loop.py:412-437`).
- (c) Régions : `meta_emitter.cpp:433` (`regions_`), `:2142-2143` et `:2263-2264` (émission par
  région). Empreintes : `m0boy/tests/test_meta_target_e2e.py:401-446` compare le `run_hash` et la WRAM
  du build précis à l'interpréteur et vérifie que l'interpréteur intégré redonne le hash de référence ;
  `m0boy/tests/test_gb_port.py:60-72` compare image, son, WRAM, `run_hash` au build fidèle et au
  `--interp`. **Non vérifié pour l'état complet** : `parse` lit `state_hash`
  (`test_meta_target_e2e.py:360-376`) mais les contrôles contre l'interpréteur n'utilisent que
  `run_hash`/`wram_hash` (`:611-616`) ; `state_hash` n'est comparé qu'entre variantes natives
  (`:583-606`) ; `cov_loop.py:410-437` compare deux passes natives, pas `--interp`.
- (d) Traducteur unique SM83 : `meta_emitter.cpp:2142-2143` ; `test_one_translator.py:16-17` vérifie
  sa présence et l'appel `run_meta_target` dans `main.cpp`. Test : `one_translator_per_processor`.
- (e) `memscan/tests/bench_platforms.py:181-204` (fixture SM83 synthétique, K=128/256, 20 trames, cible
  meta), référence `bench_reference.json:2-4` (12,91). Test : `bench_gb`.
- (f) **Non conforme sur `--rtcode`** : `m0boy/recompiler/src/build.cpp:607` transmet
  automatiquement l'archive `.rtcode` ; `meta_emitter.cpp:738-787` découpe alors lui-même les octets
  en instructions par `op_length(run.bytes[o])` (`:782-786`), c'est-à-dire une marche de décodage dans
  `m0recomp`, hors de deepeel. Le chemin v1 ROM est, lui, limité aux têtes (`meta_emitter.cpp:536-540`)
  et vérifié par `cov_loop_gb` (`cov_loop.py:138-157`), qui ne passe pas `--rtcode`.

### Game Boy Color

- (a) Même lecteur `meta_emitter.cpp:505-540` ; test `cov_loop_gbc` (`cov_loop.py:365` : même générateur
  `gameboy`, cible `meta`, fixture à en-tête CGB). Limite : `cov_loop_gbc` n'active pas `--cgb` (le
  générateur ne l'accepte que pour `pc`, `meta_emitter.cpp:2686-2689`, et `build.cpp:604` ne l'ajoute
  que pour `pc`) : il vérifie le chemin SM83/couverture, pas le mode couleur.
- (b) Même runtime `gbl_cpu.c:431-456` (même en-tête `gb` en mode CGB) ; test `cov_loop_gbc`.
- (c) Mêmes régions `meta_emitter.cpp:433,2142-2143,2263-2264` ; `m0boy/tests/test_meta_cgb_e2e.py:183-194`
  compare `run_hash` précis/rapide à `--interp` avec `--cgb`, et vérifie les relectures WRAM.
  **Non vérifié pour `state_hash`** : le test ne compare que `run_hash` et les octets relus,
  `state_hash` n'entre pas dans la comparaison.
- (d) Même SM83 unique ; test `one_translator_per_processor`.
- (e) `bench_gbc` réutilise la fixture et le générateur de `bench_gb` avec
  `cgb=True` (`bench_platforms.py:181-204`) : cible `meta`, sans `--cgb`, donc coût du même SM83 en
  mode DMG ; référence `bench_reference.json:5-7` (12,91). Test : `bench_gbc`.
- (f) Même chemin `--rtcode` fautif que Game Boy (`meta_emitter.cpp:782-786`, `build.cpp:607`) ;
  `cov_loop_gbc` ne couvre que le chemin v1 ROM.

### NES

- (a) `m0boy/recompiler/src/system/nes/generator.cpp:58-98` : en-tête v1 exigé (`:71-74`), lecture
  par `each_cov_head` (`:75-93`). Test : `cov_loop_nes`.
- (b) `m0boy/targets/nes/runtime/6502.c:22-32` et `:579-585` : en-tête `# deepeel nes coverage v1` et
  `m0_cov_add_v1_fields` par instruction interprétée. Test : `cov_loop_nes`.
- (c) Régions et plan dans le traducteur commun : `m0boy/recompiler/src/cpu/m6502/translator.cpp:434-453`
  (construction des régions), `:500-547` (émission), `:426` (entrées). Tests :
  `m0boy/tests/test_nes_e2e.py:361-375` (`run_hash` natif = `--interp`, cycles à 600 près) et
  `m0boy/tests/test_nes_port.py:64-75` (image et son du port = `--interp`).
- (d) Traducteur 6502 unique `cpu/m6502/translator.cpp` ; `system/nes/emitter.cpp:620-640` et
  `system/pce/emitter.cpp:876-899` l'appellent ; `test_one_translator.py:23-25` le vérifie. Test :
  `one_translator_per_processor`.
- (e) `bench_platforms.py:383-410` (banc CPU 6502 sans attente) ; référence
  `bench_reference.json:20-22` (8,52). Test : `bench_nes`.
- (f) Générateur limité à `each_cov_head` ; `NesPlatform::roots()`
  (`system/nes/emitter.cpp:57-64`) lit les vecteurs seulement pour marquer des entrées déjà présentes
  (`translator.cpp:426`), sans décoder de nouvelle instruction. Test : `cov_loop_nes`.

### SNES

- (a) `m0boy/recompiler/src/system/snes/generator.cpp:59-97` : en-tête v1 (`:76-77`), `each_cov_head`
  (`:78-92`), jetons `@`/`~` conservés. Test : `cov_loop_snes`.
- (b) `m0boy/targets/snes/runtime/snes_cpu.c:26-56` (en-tête, `m0_cov_add_v1` avec contexte 10
  chiffres), `:1747-1748` et `:1824-1828` (signalement par instruction interprétée). Test :
  `cov_loop_snes`.
- (c) Régions : `system/snes/emitter.cpp:350`, `:582-593` (plan), `:1561-1566` (émission). Tests :
  `snes_native_end_to_end` (`m0boy/tests/test_snes_e2e.py:139-151`, sortie native = `--interp`, y
  compris `run_hash` et cycles), `snes_recompilation_total` (`tests/test_snes_recomp.py:96-110`, état
  complet par opcode/contexte comparé à l'interpréteur), `snes_port_end_to_end`
  (`tests/test_snes_port.py:58-63`), `snes_audio` (`tests/test_snes_audio.py:228-235`, ligne
  complète et WAV).
- (d) Traducteur 65C816 unique `system/snes/emitter.cpp`, séparé du 6502 (justification dans
  CONVENTIONS) ; `generator.cpp:232` l'appelle ; `test_one_translator.py:31`. Test :
  `one_translator_per_processor`.
- (e) `bench_platforms.py:973-1020` (banc CPU 2 000 000 cycles) ; référence
  `bench_reference.json:26-28` (60,0). Test : `bench_snes`.
- (f) Générateur limité aux têtes ; `select()` ne décode que les entrées de couverture
  (`emitter.cpp:469-484`) ; le vecteur reset n'est qu'une marque sur une entrée existante. Test :
  `cov_loop_snes`.

### Mega Drive

- (a) Chemin complet : `m0boy/recompiler/src/system/megadrive/generator.cpp:100-131` (en-tête v1,
  `each_cov_line`, filtre `kStart` `:127-130`) ; profil compact : `:377-388` (en-tête v1,
  `each_cov_head`). Test : `cov_loop_md` (cible `pc`, `cov_loop.py:378`) ; le profil compact lit aussi
  la v1 mais n'est pas couvert par `cov_loop_md`.
- (b) **Non conforme pour le profil compact** : le 68000 complet écrit bien ses manques v1
  (`m0boy/targets/megadrive/runtime/md_full_cpu.c:30-40`) et le Z80 son aussi
  (`targets/megadrive/runtime/md_full_audio.c:284-290`), ce que vérifie `cov_loop_md`. Mais le
  programme recompilé par défaut (`--target desktop`, `recompiler/src/main.cpp:654`) est le profil
  compact : `targets/megadrive/host/md_host.c:23-57` et `targets/megadrive/runtime/md.c:170-205`
  n'incluent pas `m0_partial_cov.h` et n'appellent jamais `m0_cov_on` / `M0_COVERAGE` ; aucun manque
  n'est restitué.
- (c) **Non conforme pour le profil compact** : le 68000 complet est traduit par régions
  (`recompiler/src/cpu/m68k/emitter.cpp:108`, `:670-685`, `:984-989`) et les tests
  `md_port_end_to_end` (`tests/test_md_port.py:139-145`), `m68k_forms_md` et
  `megadrive_m68k_end_to_end` (`tests/test_megadrive_e2e.py:230-237`) comparent au `--interp`. En
  revanche le profil compact émet un `switch (m->pc)` par adresse, sans régions :
  `megadrive/generator.cpp:412-419`.
- (d) **Non conforme** : deuxième traducteur 68000 dans `megadrive/generator.cpp:302-351` (`decode`
  local, sous-ensemble), en plus du traducteur commun `recompiler/src/cpu/m68k/emitter.cpp:1-15`
  appelé par le chemin complet (`megadrive/generator.cpp:134`). `one_translator_per_processor` ne
  détecte pas ce doublon : il cherche `m68k::emit_m68k` dans le générateur
  (`tests/test_one_translator.py:27-30`, présent dans le chemin complet) et ne cherche que les motifs
  `Emitter::emit_region`/`inline Emitted emit_region` (`:52-59`).
- (e) `bench_platforms.py:1071-1097` construit le banc via `--target pc` et la couverture ; référence
  `bench_reference.json:29-31` (30,21). Test : `bench_md`.
- (f) Les deux chemins ne prennent que des têtes de couverture : complet `generator.cpp:109-131`,
  compact `:384-387` ; aucune marche de branches. Test : `cov_loop_md` pour le chemin `pc` ; le profil
  compact n'est pas couvert par ce test (lecture seule du code).

### PC Engine (HuCard)

- (a) `m0boy/recompiler/src/system/pce/generator.cpp:61-101` : en-tête v1 (`:78-79`), `each_cov_head`
  (`:80-96`), jetons `@`/`~MPR` conservés. Test : `cov_loop_pce`.
- (b) `m0boy/targets/pce/runtime/huc6280.c:28`, `:31-56`, `:270-281`, `:840-846` : en-tête v1 et
  `m0_cov_add_v1` avec `@pc` et `~mpr_key` (16 chiffres) pour les instructions interprétées. Test :
  `cov_loop_pce`.
- (c) Mêmes régions du traducteur 6502 commun (`cpu/m6502/translator.cpp:434-453`, `:500-547`),
  `system/pce/emitter.cpp:876-899`. Tests : `pce_end_to_end`
  (`tests/test_pce_e2e.py:589-612`, `run_hash` = projet interpréteur) et `pce_port_end_to_end`
  (`tests/test_pce_port.py:62-70`, image et son du port = `--interp`).
- (d) Traducteur 6502/HuC6280 unique `cpu/m6502/translator.cpp`, appelé par
  `system/pce/emitter.cpp:876-899` ; `test_one_translator.py:23-25`. Test :
  `one_translator_per_processor`.
- (e) `bench_platforms.py:383-410` via `tests/6502_bench.py pce` ; référence
  `bench_reference.json:23-25` (21,31). Test : `bench_pce`.
- (f) Générateur limité aux têtes ; émetteur `select` limité à la couverture
  (`system/pce/emitter.cpp` via traducteur commun) ; `roots()` ne marque que des entrées existantes
  (`pce/emitter.cpp:46-54`). Test : `cov_loop_pce`.

### PC Engine CD

- (a) Même générateur PCE : `pce/generator.cpp:61-101`, avec les offsets de piste ;
  `test_pce_cd_e2e` vérifie la couverture v1 sur les offsets de piste (`tests/test_pce_cd_e2e.py:225-232`).
  Test : `cov_loop_pcecd`.
- (b) `huc6280.c:28`, `:32-41` (branche `PCE_CD`, source = offset de piste) et `:55-56` ; test
  `cov_loop_pcecd`.
- (c) Mêmes régions du traducteur 6502 commun (`cpu/m6502/translator.cpp:434-453`) et générateur
  `pce/generator.cpp:258-260` ; `tests/test_pce_cd_e2e.py:233-246` compare `run_hash` natif au
  projet interpréteur, puis au `--interp` du même binaire, et compare les octets PPM et WAV. Test :
  `pce_cd_end_to_end`.
- (d) Même traducteur 6502/HuC6280 unique (`pce/emitter.cpp:876-899`, `test_one_translator.py:23-25`).
  Test : `one_translator_per_processor`.
- (e) **Non conforme** : aucun banc ni référence PC Engine CD (`bench_platforms.PLATFORMS:1718-1741`
  n'a pas `pcecd`, la boucle CTest `memscan/tests/CMakeLists.txt:1182` non plus,
  `bench_reference.json` n'a pas d'entrée). Ce n'est pas impossible : un disque synthétique existe déjà
  (`m0boy/tests/test_pce_cd_e2e.py:181-194`).
- (f) Générateur limité aux têtes ; test `cov_loop_pcecd` (`cov_loop.py:138-157`).

### SG-1000, Master System, Game Gear, MSX

- (a) Lecteur Z80 commun `recompiler/src/system/sg1000/generator.cpp:123-185` : en-tête v1
  (`:137-140`), `parse_cov_line` (`:168-183`), filtre `kStart` (`:181-183`). Tests :
  `cov_loop_sg1000`, `cov_loop_sms`, `cov_loop_gg`, `cov_loop_msx` ; `cov_loop_sms_bank` vérifie en
  plus deux banques au même PC (`memscan/tests/cov_loop.py:470-519`).
- (b) SG-1000 et MSX : `m0boy/targets/sg1000/runtime/sg1000.c:506-583` (en-tête MSX/SG-1000 `:579-581`,
  `m0_cov_add_v1_fields` `:566-569`, instructions Z80 RAM `:534-550`). Game Gear et Master System :
  `m0boy/targets/gamegear/runtime/gg.c:899-949` (en-tête SMS/GG `:944-945`, `m0_cov_add_v1_fields`
  `:932-935`, Z80 RAM `:907-923`). Tests : `cov_loop_sg1000`, `cov_loop_sms`, `cov_loop_gg`,
  `cov_loop_msx`.
- (c) Régions du traducteur Z80 commun `recompiler/src/cpu/z80/translate.cpp:330-360` (plan) et
  `:1203-1218` (sélection), via `system/sg1000/emitter.cpp:274-277`. Tests :
  - SG-1000 : `sg1000_native_end_to_end` (`m0boy/tests/test_sg1000_e2e.py:63-79` : empreintes du
    générateur = `--interp`, image et son) et `sg1000_port_end_to_end`;
  - Master System : `gg_native_end_to_end` couvre `system='sms'` (`tests/test_gg_e2e.py:313-324`),
    `sms_port_end_to_end` (`tests/test_sms_port.py:64-72`), `korean150_native_end_to_end` ;
  - Game Gear : `gg_native_end_to_end`, `gg_port_end_to_end`;
  - MSX : `msx_native_end_to_end` (`tests/test_msx_e2e.py:56-78`), `msx_port_end_to_end`.
- (d) Traducteur Z80 unique `cpu/z80/translate.cpp`, appelé par `system/sg1000/emitter.cpp:274-277` ;
  `emit_ram_code` partagé pour le Z80 en RAM (`sg1000/generator.cpp:664-670`,
  `cpu/z80/ram_code.cpp:298-325`) ; `test_one_translator.py:18-22`. Test :
  `one_translator_per_processor`.
- (e) `bench_z80` : `bench_platforms.py:304-342` et références `bench_reference.json:8-19` :
  SG-1000 13,45 ; Master System 16,24 ; Game Gear 16,24 ; MSX 17,25. Tests : `bench_sg1000`,
  `bench_sms`, `bench_gg`, `bench_msx`.
- (f) Générateur limité aux têtes `kStart` ; `select` Z80 ne part que des têtes de couverture
  (`cpu/z80/translate.cpp:1-5`, `:1203-1218`) ; `vectors()`/`entries` ne marquent que des instructions
  déjà présentes (`translate.cpp:371-374`). Tests : `cov_loop_sg1000`, `cov_loop_sms`, `cov_loop_gg`,
  `cov_loop_msx`.

### Neo Geo

- (a) `m0boy/recompiler/src/system/neogeo/generator.cpp:44-96` : `each_cov_line` (`:72-89`), filtre
  `code()` + `kStart` (`:84`). Test : `cov_loop_neogeo`. Remarque : `read_starts` ne vérifie pas
  l'en-tête v1 (absence de `is_cov_header` dans cette fonction).
- (b) `m0boy/targets/neogeo/runtime/neogeo.c:135-170` : en-tête `neogeo` (`:18`), manques 68000
  (`:135-147`), Z80 ROM (`:162-169`) et Z80 RAM (`:150-159`). Test : `cov_loop_neogeo`.
- (c) Régions 68000 : `recompiler/src/cpu/m68k/emitter.cpp:108`, `:670-685`, `:984-999` ;
  Z80 son par le traducteur Z80 commun `system/neogeo/z80_emitter.cpp:218-270` et
  `cpu/z80/translate.cpp:330-360`. Tests : `ng_port_end_to_end`
  (`tests/test_ng_port.py:173-185` : ligne d'état, `state_hash`, image et son égaux au `--interp`),
  `m68k_forms_ng` (`neogeo_native_parity`), `cov_loop_neogeo`.
- (d) `generator.cpp:138` appelle `m68k::emit_m68k_banked` (traducteur commun
  `cpu/m68k/emitter.cpp`), `z80_emitter.cpp:265` appelle `z80tr::translate` ;
  `test_one_translator.py:27-30` et `:18-22`. Test : `one_translator_per_processor`. Réserve :
  l'unicité globale du traducteur 68000 est fausse à cause du profil compact Mega Drive.
- (e) `bench_platforms.py:1187-1275` ; références `bench_reference.json:35-40` : Z80 son 21,19
  (`bench_neogeo`), 68000 21,61 (`bench_neogeo68k`). Tests : `bench_neogeo`, `bench_neogeo68k`.
- (f) `read_starts` ne fait aucune marche : seulement les lignes `kStart` (`generator.cpp:72-89`) ;
  `m68k::Emitter::select` ne décode que les graines (`cpu/m68k/emitter.cpp:656-667`) ; Z80 même
  principe. Test : `cov_loop_neogeo`.

### Neo Geo Pocket

- (a) `m0boy/recompiler/src/system/ngp/generator.cpp:150-180` : en-tête v1 (`:154-155`),
  `each_cov_line` (`:159-173`), filtre `kStart` (`:174-179`). Test : `cov_loop_ngp`.
- (b) TLCS-900H : `m0boy/targets/ngp/runtime/ngp_cpu.c:18-27` (en-tête `ngp`, `m0_cov_add_v1`) ;
  Z80 son : `targets/ngp/runtime/ngp_z80.c:169-181` (`m0_cov_add_z80_v1`). Test : `cov_loop_ngp`.
- (c) Régions TLCS-900H : `system/ngp/emitter.cpp:1027-1040` (sélection), `:1041-1058` (découpage en
  régions), `:1086-1093` (émission) ; Z80 RAM par `emit_ram_code` (`ngp/generator.cpp:210`). Tests :
  `ngp_end_to_end` (`tests/test_ngp_e2e.py:124-140`, natif = `--interp` = harnais ; `:108-115` hash
  généré = hash interpréteur) et `ngp_port_end_to_end` (`tests/test_ngp_port.py:53-65`, image, son et
  dernière ligne = `--interp`).
- (d) Traducteur TLCS-900H unique `system/ngp/emitter.cpp` (`ngp/generator.cpp:184`) ; Z80 par
  `emit_ram_code` commun (`ngp/generator.cpp:210`) ; `test_one_translator.py:32` et `:18-22`. Test :
  `one_translator_per_processor`.
- (e) `bench_platforms.py:1277-1313` ; référence `bench_reference.json:41-43` (26,35). Test :
  `bench_ngp`.
- (f) Générateur limité aux têtes ; `emit_code` ne boucle que sur `options.heads`
  (`ngp/emitter.cpp:1027-1039`), aucune marche de découverte. Test : `cov_loop_ngp`.

### WonderSwan

- (a) `m0boy/recompiler/src/system/wonderswan/generator.cpp:99-105` : `each_cov_head` directement.
  Test : `cov_loop_ws`. Remarque : le générateur ne vérifie pas `is_cov_header`.
- (b) `m0boy/targets/wonderswan/runtime/ws_cpu.c:9-25` : en-tête `ws`, `m0_cov_add_v1` avec `@pc` et
  `~cs` (4 chiffres). Test : `cov_loop_ws`.
- (c) Régions : `system/wonderswan/emitter.cpp:569-585` (sélection), `:620-638` (découpage),
  `:720` et `:1642` (émission). Tests : `wonderswan_end_to_end` (`tests/test_ws_e2e.py:74-90`,
  `run_hash`/`state_hash`/image/RAM = interpréteur et `--interp`, `:146-152` pour le port) et
  `wonderswan_random` (`tests/test_ws_random.py:212-216`).
- (d) Traducteur V30MZ unique `system/wonderswan/emitter.cpp`, appelé par `generator.cpp:107` ;
  `test_one_translator.py:33`. Test : `one_translator_per_processor`.
- (e) `bench_platforms.py:1315-1394` ; références `bench_reference.json:44-49` (47,32 pour `ws` et
  `ws_port`). Tests : `bench_ws`, `bench_ws_port`.
- (f) `select` ne part que des têtes (`emitter.cpp:571-584`) ; `plan` ne marque que des entrées
  existantes (`:594-610`). Test : `cov_loop_ws`.

### Vectrex

- (a) `m0boy/recompiler/src/system/vectrex/generator.cpp:110-131` : en-tête v1 (`:121-122`),
  `each_cov_head` (`:124-128`). Test : `cov_loop_vectrex`.
- (b) `m0boy/targets/vectrex/runtime/m6809_run.c:18-29` : en-tête `vectrex`, `m0_cov_add` par
  instruction interprétée. Test : `cov_loop_vectrex`.
- (c) Régions : `system/vectrex/emitter.cpp:521-547` (sélection), `:577-598` (plan), `:937-954`
  (émission). Test : `vectrex_end_to_end` (`tests/test_vectrex_e2e.py:333-356` : ligne d'état hors
  drapeaux CC, image PPM, son WAV et `run_hash` égaux à `--interp` ; 8 graines aléatoires aux lignes
  366-390).
- (d) Traducteur 6809 unique `system/vectrex/emitter.cpp`, appelé par `generator.cpp:194` ;
  `test_one_translator.py:26`. Test : `one_translator_per_processor`.
- (e) `bench_platforms.py:1131-1164` ; référence `bench_reference.json:32-34` (18,0). Test :
  `bench_vectrex`.
- (f) `select` ne prend que les têtes de couverture (`emitter.cpp:521-524`) ; aucune marche de branches
  ni de vecteurs dans `m0recomp` ; test `cov_loop_vectrex`.

### DOS (LE)

- (a) `m0boy/recompiler/src/system/dos/generator.cpp:234-261` : en-tête v1 (`:244-246`),
  `each_cov_line` (`:250-260`), filtre `kStart` (`:256-259`). Tests : `cov_loop_dos`,
  `m0boy/tests/test_dos_e2e.py:76-87`.
- (b) `m0boy/targets/dos/host/dos_gen_host.c:121-146` : en-tête v1 DOS et `m0_cov_add` par instruction
  interprétée (`:144`). Tests : `cov_loop_dos` et `dos_end_to_end`
  (`tests/test_dos_e2e.py:114-141` : en-tête v1, `# rom`, reconstruction, aucun manque résiduel hors
  opcodes contrôlés).
- (c) Régions : `system/dos/emitter.cpp:421-455` (plan), `:1126-1129` (émission) ; tests
  `dos_end_to_end` (`tests/test_dos_e2e.py:88-110`, `run_hash`/`state_hash`/image/RAM = `--interp`) et
  `dos_random` (`tests/test_dos_random.py:235-243`).
- (d) Traducteur x86 32 bits unique `system/dos/emitter.cpp` (`generator.cpp:272`) ; décodeur x86
  partagé avec V30MZ mais émetteurs distincts (processeurs distincts) ; `test_one_translator.py:34`.
  Test : `one_translator_per_processor`.
- (e) `bench_platforms.py:1429-1455` ; référence `bench_reference.json:50-52` (19,29). Test :
  `bench_dos`. `bench_dos_com` existe (`bench_platforms.py:1406-1428`, référence `:53-55` 228,15) et
  mesure le COM interprété sans recompilation.
- (f) Générateur limité aux têtes `kStart` ; `Emitter::select` ne part que de `opt_.starts`
  (`system/dos/emitter.cpp:409-419`) ; `dos_end_to_end` vérifie qu'un projet sans couverture traduit
  zéro instruction (`tests/test_dos_e2e.py:101-110`). Tests : `cov_loop_dos`, `dos_end_to_end`.

### Cortex-M0+ META et Pokitto

- (a) Même générateur `m0boy/recompiler/src/system/m0plus/generator.cpp:23-48` : en-tête v1
  (`:32-37`), `each_cov_head` (`:40-45`), base flash `0x4000` pour META et `0` pour Pokitto (`:521`).
  Tests : `cov_loop_meta`, `cov_loop_pokitto`.
- (b) `m0boy/targets/m0plus/runtime/m0_cpu.c:25-34` (en-tête `meta`/`pokitto`, `m0_cov_add` par
  instruction interprétée) ; le chemin gm0 écrit aussi la v1 (`targets/m0plus/gm0/gm0.c:4621-4633`).
  Tests : `cov_loop_meta`, `cov_loop_pokitto`.
- (c) Traduction par pages en chaînes C : `m0plus/generator.cpp:133-137` (une fonction C par page de
  1 Kio), `:299-321` (émission des pages et tables de dispatch), `:559-787` (corps des instructions à
  partir des têtes). Tests : `m0plus_native_end_to_end`
  (`m0boy/tests/test_m0plus_e2e.py:152-160` pour META, ligne complète hors `idle_skipped` = `--interp` ;
  `:175-180` et `pokitto_board` `:106-117` pour Pokitto, `run_hash` = `--interp`) et
  `m0plus_random` (`tests/test_m0plus_random.py:385-393`, natif = `--interp` sur Pokitto avec
  couverture complète et amincie).
- (d) Traducteur Thumb-1 unique `system/m0plus/generator.cpp` pour les deux cartes ;
  `test_one_translator.py:35`. Test : `one_translator_per_processor`.
- (e) `bench_platforms.py:1458-1596` ; références `bench_reference.json:56-60` : META 12,11
  (`bench_meta`), Pokitto 19,0 (`bench_pokitto`). Tests : `bench_meta`, `bench_pokitto`.
- (f) `coverage_heads` ne lit que les têtes `kStart` (`m0plus/generator.cpp:25-27`, `:40-45`) ; aucun
  balayage de vecteurs, pointeurs ou tables ; tests `cov_loop_meta`, `cov_loop_pokitto`.

### PICO-8

- (a) **Impossible** : la cartouche est du Lua texte compilé en entier par `p8c`
  (`m0boy/recompiler/src/system/pico8/generator.cpp:72-78`, `pico8/p8c.c:1-8`) ; il n'y a ni machine
  invitée adressable ni flux d'octets de code invité à couvrir, donc pas de couverture v1 de deepeel à
  lire. Aucun CTest n'est enregistré ici : le test `pico8_native_end_to_end` est conditionnel à
  `TARGET p8c` (`m0boy/CMakeLists.txt:1101-1106`), lui-même conditionné à la présence de femto8
  (`recompiler/CMakeLists.txt:178-207`), absente de ce checkout.
- (b) **Impossible** : `p8c` émet directement des fonctions C par fonction Lua
  (`pico8/p8c.c:161-182`) exécutées par `p8_gen_run_main()` (`targets/pico8/runtime/p8main.c:15-35`) ;
  il n'y a pas d'interpréteur invité de repli qui produirait des instructions interprétées à restituer.
- (c) **Non conforme** : pas de traduction par régions (une fonction C par fonction Lua,
  `p8c.c:161-182`) et pas d'option `--interp` dans le runtime généré ; `pico8_native_end_to_end`
  (`tests/test_pico8_e2e.py:127-129`) compare seulement l'empreinte d'écran à une constante
  `EXPECTED_HASH` issue de femto8, pas à un interpréteur gardé en option.
- (d) **Non vérifié** : `p8c.c` est l'unique compilateur Lua, appelé par `pico8/generator.cpp:72-78`,
  mais `one_translator_per_processor` ne l'inclut pas dans sa table (`tests/test_one_translator.py:15-36`).
  Aucun CTest ne vérifie l'unicité pour PICO-8.
- (e) **Impossible** : il n'y a pas de processeur invité ni de compteur d'instructions invitées ;
  `p8c` compile le Lua en C par opcode Lua, sans ensemble d'instructions invitées mesuré. Aucun CTest
  de coût n'existe (`bench_platforms.py:1718-1741`).
- (f) **Impossible** : il n'y a pas de code binaire invité à analyser ni de mélange code/données ;
  `p8c` fait la compilation complète du texte Lua (`p8c.c:1-8`, `:402-448`), pas une analyse statique
  de découverte de code dans `m0recomp`. Aucun CTest.

## Manques classés du plus petit au plus gros

1. **Valeurs de référence désynchronisées de la doc** (coût : documentation). `bench_reference.json`
   porte `snes=60.0` (`:26-28`), `ws=47.32` et `ws_port=47.32` (`:44-49`), alors que CONVENTIONS donne
   59,43 et 44,44 ; la doc ne mentionne pas `bench_ws_port` ni `bench_dos_com`. Action vérifiable :
   réexécuter `ctest -R 'bench_(snes|ws|ws_port|dos_com)$'` et aligner la doc sur
   `bench_reference.json` (ou remesurer et mettre à jour le JSON).
2. **`head_limit` trop permissif** (coût : test). `memscan/tests/cov_loop.py:150-157` accepte
   `count == 0` avec une tête fournie ; il ne prouve pas que la tête listée est traduite. Action :
   exiger `count == 0` pour `head_none` et `count == 1` pour `head_one` (ou comparer l'ensemble
   compilé), puis relancer les `cov_loop_*`.
3. **En-tête v1 non validé par deux générateurs** (coût : petite validation). Neo Geo
   (`system/neogeo/generator.cpp:65-89`) et WonderSwan (`system/wonderswan/generator.cpp:99-105`)
   lisent la v1 sans appeler `is_cov_header`, contrairement aux autres plateformes. Action : ajouter
   le contrôle d'en-tête et un test de refus d'un profil non v1 dans `cov_loop_neogeo` et
   `cov_loop_ws` (comme les tests de refus NES/Sega).
4. **Banc GBC non spécifique** (coût : petite fixture). `bench_gbc` utilise la même fixture et la
   même cible `meta` que `bench_gb`, sans `--cgb` (`bench_platforms.py:181-204` ; `--cgb` refusé hors
   `pc` par `meta_emitter.cpp:2686-2689`) ; de même `cov_loop_gbc` (`cov_loop.py:365`) n'active pas le
   mode couleur. Action : ajouter un banc GBC `--cgb` (fixture avec banques VRAM/WRAM ou GDMA) et une
   référence distincte, plus un `cov_loop_gbc` en cible `pc --cgb`.
5. **Couverture de test incomplète pour `cov_loop`** (coût : petit test). `cov_loop_dos` garde une
   liste blanche d'opcodes `declined=(0xCD,0xEE,0x8E)` (`cov_loop.py:367`) qui autorise encore des
   manques alors que `test_dos_e2e.py:132-141` vérifie leur absence ; `cov_loop.py` ne fait pas relire
   les fichiers de manques par deepeel (`eat_partial_file`, `memscan/src/explore/auto.c:615-638`) et
   ne compare jamais à `--interp`. Action : supprimer la liste blanche DOS, ajouter un test de
   relecture deepeel d'un `*.partial.cov` produit par un hôte, et ajouter un passage `--interp` aux
   empreintes de `cov_loop`.
6. **`test_one_translator.py` incomplet** (coût : petit script). Il ne détecte pas le `decode` local
   du profil compact Mega Drive (`system/megadrive/generator.cpp:302-351`) et ne couvre pas PICO-8
   (`tests/test_one_translator.py:15-36`). Action : chercher aussi toute fonction locale de décodage
   d'opcodes 68000 et ajouter `pico8` (`p8c.c`) à la table ; le test doit échouer sur le doublon actuel.
7. **Game Boy/GBC : `state_hash` non comparé à l'interpréteur** (coût : moyen). Les tests comparent
   `run_hash` et la WRAM (`test_meta_target_e2e.py:611-616`, `test_meta_cgb_e2e.py:193-194`), mais pas
   `state_hash` qui est pourtant lu (`test_meta_target_e2e.py:375-376`) ; seul `run_hash`/image/son/WRAM
   est vérifié par `test_gb_port.py:60-72`. Action : ajouter une comparaison `state_hash` natif vs
   `--interp` dans les tests GB et GBC, puis corriger l'écart de TIMA paresseuse / PC au rappel d'image
   s'il apparaît.
8. **Game Boy/GBC : marche d'octets rtcode dans `m0recomp`** (coût : moyen). `meta_emitter.cpp:782-786`
   découpe les octets de `--rtcode` avec `op_length`, et `build.cpp:607` transmet automatiquement le
   fichier `.rtcode` ; c'est une découverte de débuts d'instruction dans `m0recomp`. Action :
   faire émettre par deepeel les départs d'instruction (ou des lignes v1 dédiées) dans rtcode, ou
   déplacer ce découpage dans deepeel ; ajouter un CTest `--rtcode` qui vérifie que `m0recomp`
   n'ajoute aucune tête et compile les seuls départs fournis.
9. **PC Engine CD : aucun coût consigné** (coût : moyen). Pas d'entrée `pcecd` dans
   `bench_platforms.PLATFORMS` (`:1718-1741`), dans la boucle CTest (`memscan/tests/CMakeLists.txt:1182`)
   ni dans `bench_reference.json`. Action : ajouter `bench_pcecd` sur le disque synthétique existant
   (`test_pce_cd_e2e.py:181-194`) avec boucle de calcul chargée en RAM CD, l'enregistrer dans le JSON
   et ajouter le CTest `bench_pcecd`.
10. **Mega Drive compact : pas de restitution v1 des manques** (coût : moyen). `--target desktop`
    (cible par défaut, `recompiler/src/main.cpp:654`) n'inclut pas `m0_partial_cov.h`
    (`targets/megadrive/host/md_host.c:1-57`, `targets/megadrive/runtime/md.c:170-205`) ; seuls les
    fichiers full natifs (`md_full_cpu.c:30-40`, `md_full_audio.c:284-290`) écrivent la v1. Action :
    ajouter le signalement `M0_COVERAGE` dans `md_run_interp`/l'hôte compact (ou supprimer le profil
    compact), puis faire tourner `cov_loop_md` aussi sur `--target desktop`/`meta`.
11. **Mega Drive compact : traduction sans régions** (coût : moyen/gros). Le profil compact émet un
    `switch (m->pc)` par instruction (`megadrive/generator.cpp:412-419`), hors du traducteur 68000
    commun par régions (`cpu/m68k/emitter.cpp:670-685`). Action : router les cibles compactes vers
    l'émetteur commun (ou retirer le profil compact) et ajouter un contrôle du nombre de régions dans
    un test Mega Drive desktop/meta.
12. **Mega Drive : second traducteur 68000** (coût : gros). `decode()` local
    (`megadrive/generator.cpp:302-351`) viole « un traducteur par processeur » ; `one_translator`
    passe parce qu'il ne lit que le motif d'appel du chemin complet (`test_one_translator.py:27-30`,
    `:52-59`). Action : supprimer ce traducteur local et passer par `cpu/m68k/emitter.cpp` pour tous
    les modes, puis étendre `test_one_translator.py` pour interdire ce doublon (voir manque 6).
13. **PICO-8 : pas d'oracle interpréteur ni de test exécutable ici** (coût : gros). `p8c` n'offre pas
    d'option `--interp` (`pico8/generator.cpp:72-78`, `p8c.c:161-182`), le test
    `pico8_native_end_to_end` compare à une constante femto8 (`test_pico8_e2e.py:127-129`) et n'est
    enregistré que si `TARGET p8c` (`m0boy/CMakeLists.txt:1101-1106`), donc absent sans femto8.
    Action : rendre femto8 disponible à la construction (ou fournir un oracle Lua intégré derrière
    `--interp`), comparer les empreintes natives à cet oracle dans un CTest exécuté, et ajouter `p8c`
    à `one_translator_per_processor` (voir manque 6).

## Remarques hors manques

- Les points (a), (b), (f) de PCE CD, DOS, Vectrex et Cortex-M0+ lisent/écrivent la v1 sans jeton `@/~`
  dans leurs hôtes (`cov_loop.py:366-369` les marque `no_tokens=True`) : les jetons sont facultatifs
  dans le format commun (`deepeel_cov.h:6-9`).
- Le profil compact Mega Drive porte un commentaire `md.c:168-169` parlant d'une « static walk » : le
  générateur actuel ne marche plus, il lit les têtes `kStart` (`generator.cpp:384-387`).
- Les commentaires de `system/snes/emitter.cpp:7-15` et `system/ngp/generator.cpp:134-137` parlent
  encore de « walk » ; le code de sélection correspondant ne décode que la couverture
  (`snes/emitter.cpp:469-484`, `ngp/emitter.cpp:1031-1039`).
