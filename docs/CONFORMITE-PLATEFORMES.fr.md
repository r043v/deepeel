# Conformité des plateformes hors Saturn, GBA et GP32

Relevé du 28 décembre 2026, par lecture du code de `m0boy` et de `memscan` et des scripts de test
déclarés dans les `CMakeLists.txt`. Contrôles rejoués le 28 décembre 2026 : `python3
m0boy/tests/test_one_translator.py` (`one translator per processor: 11 processors checked`, code 0),
`ctest -R 'bench_(snes|ws|ws_port|dos_com)$'` (4/4 passés), `ctest -R '^cov_loop_'` (19/19 passés),
`m0boy/tests/test_meta_target_e2e.py` et `m0boy/tests/test_meta_cgb_e2e.py` (code 0) ; les autres tests
CTest sont cités d'après leur déclaration et leur source, sans reconstruction complète dans ce relevé.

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
| Game Boy | conforme — `cov_loop_gb` | conforme — `cov_loop_gb` | conforme — `meta_target_end_to_end`, `gb_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_gb` (12,91) | conforme — `cov_loop_gb`, `gb_rtcode_heads` |
| Game Boy Color | conforme — `cov_loop_gbc` | conforme — `cov_loop_gbc` | conforme — `meta_cgb_e2e` | conforme — `one_translator_per_processor` | conforme — `bench_gbc` (53,19 ; banc CGB `--cgb` dédié) | conforme — `cov_loop_gbc`, `gb_rtcode_heads` |
| NES | conforme — `cov_loop_nes` | conforme — `cov_loop_nes` | conforme — `nes_end_to_end`, `nes_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_nes` (8,52) | conforme — `cov_loop_nes` |
| SNES | conforme — `cov_loop_snes` | conforme — `cov_loop_snes` | conforme — `snes_native_end_to_end`, `snes_recompilation_total`, `snes_port_end_to_end`, `snes_audio` | conforme — `one_translator_per_processor` | conforme — `bench_snes` (60,0) | conforme — `cov_loop_snes` |
| Mega Drive | conforme — `cov_loop_md` (pc + desktop) | conforme — `cov_loop_md` (pc + desktop) | conforme — `cov_loop_md` desktop contrôle les régions, `megadrive_m68k_end_to_end`, `md_port_end_to_end`, `m68k_forms_md` | conforme — `one_translator_per_processor` | conforme — `bench_md` (30,21) | conforme — `cov_loop_md` |
| PC Engine (HuCard) | conforme — `cov_loop_pce` | conforme — `cov_loop_pce` | conforme — `pce_end_to_end`, `pce_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_pce` (21,31) | conforme — `cov_loop_pce` |
| PC Engine CD | conforme — `cov_loop_pcecd` | conforme — `cov_loop_pcecd` | conforme — `pce_cd_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_pcecd` (14,50) | conforme — `cov_loop_pcecd` |
| SG-1000 | conforme — `cov_loop_sg1000` | conforme — `cov_loop_sg1000` | conforme — `sg1000_native_end_to_end`, `sg1000_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_sg1000` (13,45) | conforme — `cov_loop_sg1000` |
| Master System | conforme — `cov_loop_sms`, `cov_loop_sms_bank` | conforme — `cov_loop_sms` | conforme — `gg_native_end_to_end` (boucle SMS), `sms_port_end_to_end`, `korean150_native_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_sms` (16,24) | conforme — `cov_loop_sms` |
| Game Gear | conforme — `cov_loop_gg` | conforme — `cov_loop_gg` | conforme — `gg_native_end_to_end`, `gg_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_gg` (16,24) | conforme — `cov_loop_gg` |
| MSX | conforme — `cov_loop_msx` | conforme — `cov_loop_msx` | conforme — `msx_native_end_to_end`, `msx_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_msx` (17,25) | conforme — `cov_loop_msx` |
| Neo Geo | conforme — `cov_loop_neogeo` | conforme — `cov_loop_neogeo` | conforme — `ng_port_end_to_end`, `m68k_forms_ng`, `neogeo_native_parity` | conforme — `one_translator_per_processor` | conforme — `bench_neogeo` (21,19), `bench_neogeo68k` (21,61) | conforme — `cov_loop_neogeo` |
| Neo Geo Pocket | conforme — `cov_loop_ngp` | conforme — `cov_loop_ngp` | conforme — `ngp_end_to_end`, `ngp_port_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_ngp` (26,35) | conforme — `cov_loop_ngp` |
| WonderSwan | conforme — `cov_loop_ws` | conforme — `cov_loop_ws` | conforme — `wonderswan_end_to_end`, `wonderswan_random` | conforme — `one_translator_per_processor` | conforme — `bench_ws` (47,32), `bench_ws_port` (26,44) | conforme — `cov_loop_ws` |
| Vectrex | conforme — `cov_loop_vectrex` | conforme — `cov_loop_vectrex` | conforme — `vectrex_end_to_end` | conforme — `one_translator_per_processor` | conforme — `bench_vectrex` (18,0) | conforme — `cov_loop_vectrex` |
| DOS (LE) | conforme — `cov_loop_dos` | conforme — `cov_loop_dos`, `dos_end_to_end` | conforme — `dos_end_to_end`, `dos_random` | conforme — `one_translator_per_processor` | conforme — `bench_dos` (19,29 ; `bench_dos_com` hors recompilation) | conforme — `cov_loop_dos`, `dos_end_to_end` |
| Cortex-M0+ META | conforme — `cov_loop_meta` | conforme — `cov_loop_meta` | conforme — `m0plus_native_end_to_end`, `m0plus_random` | conforme — `one_translator_per_processor` | conforme — `bench_meta` (12,11) | conforme — `cov_loop_meta` |
| Cortex-M0+ Pokitto | conforme — `cov_loop_pokitto` | conforme — `cov_loop_pokitto` | conforme — `m0plus_native_end_to_end`, `m0plus_random` | conforme — `one_translator_per_processor` | conforme — `bench_pokitto` (19,0) | conforme — `cov_loop_pokitto` |
| PICO-8 | impossible — pas de code binaire invité | sans objet — aucun repli interprété | non conforme — comparé à femto8 (`pico8_native_end_to_end`, `tests/pico8_desync.py`), pas de `--interp` | conforme — `one_translator_per_processor` | conforme — `bench_pico8` (30,92 par opcode Lua) | impossible — pas de code binaire invité |

Les valeurs entre parenthèses sont celles de `memscan/tests/bench_reference.json`, reprises dans
`CONVENTIONS-PLATEFORMES.fr.md` et `PERFORMANCES-PLATEFORMES.fr.md` (contrôle par `ctest -R 'bench_(snes|ws|ws_port|dos_com)$'`).

## Preuves

### Dispositif commun des tests

- Lecteurs de couverture : `m0boy/recompiler/include/m0boy/deepeel_cov.h:45-61` (champs, jetons `@` et `~`),
  `:71-73` (en-tête v1), `:78-88` (instruction Z80 en RAM), `:94-98` (têtes `kStart` seules).
- Écriture des manques en v1 : `m0boy/targets/common/runtime/m0_partial_cov.h:241-267`
  (`m0_cov_add_v1_fields` / `m0_cov_add_v1`), `:273-282` (ligne Z80 RAM), `:213-227` (ligne et `# rom`).
  Relecture par deepeel : `memscan/src/explore/auto.c:612-638` (`eat_partial_file`, lignes `# rom`).
- `cov_loop_<p>` : déclaré pour `gb gbc nes snes md pce pcecd sg1000 sms sms_bank gg msx neogeo ngp ws
  vectrex dos meta pokitto` dans `memscan/tests/CMakeLists.txt:1160-1164` ; script
  `memscan/tests/cov_loop.py:138-171` (`head_limit` exige exactement zéro instruction pour la couverture
  vide et exactement une pour une seule tête, ou le refus explicite « no instruction start » de la
  couverture vide ; `refuses_non_v1` refuse tout profil sans en-tête v1), `:400-460` (couverture deepeel,
  fichier de manques v1, reconstruction avec les manques, zéro manque restant — liste blanche DOS
  supprimée —, empreintes comparées entre la première construction partiellement traduite, la seconde
  traduite et le passage `--interp` du même hôte). La relecture par deepeel d'un `*.partial.cov` produit
  par un hôte est vérifiée par `partial_cov_read.py` (CTest `partial_cov_read`) : campagne sur une
  fixture GB avec un rapport partiel déposé dans le dossier de sortie, annonce « instructions first
  seen by generated binaries (*.partial.cov) » et octet marqué code naturel conservé dans la
  couverture exportée.
- `bench_<p>` : déclaré pour `gb gbc nes snes md pce sg1000 sms gg msx neogeo neogeo68k ngp ws ws_port
  vectrex dos dos_com meta pokitto` dans `memscan/tests/CMakeLists.txt:1182-1189` ; mesure par
  `perf stat -e instructions:u` (`memscan/tests/bench_platforms.py:45-55`), comparaison à
  `bench_reference.json` (`:1758-1798`) ; sauté si `perf` échoue (`:1759-1762`).
- `one_translator_per_processor` : déclaré dans `m0boy/CMakeLists.txt:936-937` ; liste des
  11 processeurs dans `m0boy/tests/test_one_translator.py:15-38` (dont `pico8` → `p8c.c`, appelé
  par `system/pico8/generator.cpp`) ; contrôle des appels aux traducteurs et recherche des
  décodeurs locaux d'opcodes 68000 hors `cpu/m68k/emitter.cpp`, sans exception depuis le
  manque 12.

### Game Boy

- (a) `m0boy/recompiler/src/codegen/meta_emitter.cpp:505-520` lit le texte v1 (ou le chunk
  `deepeel_cov` d'une carte PNG, `m0boy/recompiler/src/codegen/deepeel_png.cpp:84-94`), exige
  l'en-tête (`meta_emitter.cpp:510-512`) et ne retient que les lignes `kStart`
  (`:536-540`). Test : `cov_loop_gb` ; le PNG est aussi couvert par
  `m0boy/tests/test_meta_target_e2e.py:457-464`.
- (b) `m0boy/targets/meta/runtime/gbl_cpu.c:431-456` écrit l'en-tête `# deepeel gb coverage v1` et
  chaque instruction interprétée par `m0_cov_add_v1_fields` (bank, offset, flags 1|32|2, hits, `@pc`,
  `~bank`). Test : `cov_loop_gb` (`cov_loop.py:427-452`).
- (c) Régions : `meta_emitter.cpp:433` (`regions_`), `:2142-2143` et `:2263-2264` (émission par
  région). Empreintes : `m0boy/tests/test_meta_target_e2e.py` compare le `run_hash`, la WRAM et le
  `state_hash` du build précis à l'interpréteur (`:419-448` construit aussi l'oracle `--interp` de
  chaque variante, `:573-581` compare `state_hash` de `precise`/`thumb_precise` au profil et à
  `--interp`) ; `m0boy/tests/test_gb_port.py:60-72` compare image, son, WRAM, `run_hash` au build
  fidèle et au `--interp`. Le `state_hash` du harnais (`targets/meta/host/gbl_host.c:78-82,783-795`)
  matérialise TIMA par `gbl_io_rd(0x05)` avant le mélange et omet `gbr.pc`, non défini au milieu
  d'une instruction ; le build rapide peut différer par ses drapeaux morts et n'est pas comparé à
  `--interp` pour `state_hash`. `cov_loop.py` compare aussi le passage `--interp` du même hôte aux
  empreintes des deux passes traduites.
- (d) Traducteur unique SM83 : `meta_emitter.cpp:2142-2143` ; `test_one_translator.py:16-17` vérifie
  sa présence et l'appel `run_meta_target` dans `main.cpp`. Test : `one_translator_per_processor`.
- (e) `memscan/tests/bench_platforms.py:181-204` (fixture SM83 synthétique, K=128/256, 20 trames, cible
  meta), référence `bench_reference.json:2-4` (12,91). Test : `bench_gb`.
- (f) **Conforme** : le chemin v1 ROM est limité aux têtes (`meta_emitter.cpp:536-540`) et vérifié
  par `cov_loop_gb`. Pour `--rtcode` (`build.cpp:607` transmet l'archive), chaque ligne de l'archive
  rtcode v1 nomme un seul départ d'instruction : `load_rtcode` prend son `pc` comme seule tête et ne
  parcourt plus ses octets avec `op_length` (supprimé). Test : `m0boy/tests/test_gb_rtcode.py`
  (CTest `gb_rtcode_heads`) ; une ligne dont les octets contiennent deux instructions ne compile que
  son `pc`, et deux lignes contiguës compilent les deux départs fournis.

### Game Boy Color

- (a) Même lecteur `meta_emitter.cpp:505-540` ; test `cov_loop_gbc` (`cov_loop.py` : fixture CGB-only
  `0x143=$C0`, cible `pc` avec `--cgb`, banques WRAM 1 (`SVBK`) et VRAM 1 (`VBK`) puis GDMA avant la
  boucle à branche). L'en-tête `# deepeel gb coverage v1` reste le format du runtime, y compris en
  mode couleur.
- (b) Même runtime `gbl_cpu.c:431-456` (même en-tête `gb` en mode CGB) ; test `cov_loop_gbc`.
- (c) Mêmes régions `meta_emitter.cpp:433,2142-2143,2263-2264` ; `m0boy/tests/test_meta_cgb_e2e.py:186-197`
  compare `run_hash` et `state_hash` précis/rapide à `--interp` avec `--cgb` (relecture par `parse`,
  `:43-50`), et vérifie les relectures WRAM.
- (d) Même SM83 unique ; test `one_translator_per_processor`.
- (e) `bench_gbc` construit un banc CGB distinct (`bench_platforms.py`, `gb_bench_rom(..., cgb=True)`):
  cartouche CGB-only (`0x143=$C0`), cible `pc` avec `--cgb`, boucle de 9 instructions en banque WRAM 1
  (`SVBK=1`, `$D100`) et gestionnaire VBlank qui fait un GDMA de 16 octets vers la banque VRAM 1
  (`VBK=1`) ; K=128/256 sur 20 trames. Référence `bench_reference.json` : 53,19 instructions hôte par
  instruction invitée (interpréteur 158,15). Test : `bench_gbc` (`--check`).
- (f) Même chemin `--rtcode` corrigé que Game Boy ; `cov_loop_gbc` couvre le chemin v1 ROM en
  `pc --cgb` et `gb_rtcode_heads` le chemin rtcode.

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

- (a) `m0boy/recompiler/src/system/megadrive/generator.cpp` (`generate_full_native`) exige
  l'en-tête v1 (`is_cov_header`), lit les lignes (`each_cov_line`) et ne retient que les têtes
  `kStart` ; il n'y a plus de second chemin compact. Test : `cov_loop_md`, qui couvre les cibles
  `pc` et `desktop` (`md_desktop`, fixture à deux régions). `--target meta` est refusé par la
  matrice de capacités.
- (b) **Conforme** : le runtime complet écrit ses manques v1 pour le 68000 (`md_full_cpu.c:30-40`)
  et le Z80 son (`md_full_audio.c:284-290`), désormais commun aux cibles `pc` et `desktop`.
  `cov_loop_md` vérifie `pc` (8 lignes initiales, 16 manques compilés) et `desktop` (18 lignes
  initiales, 13 manques compilés), aucun manque restant et empreintes égales au passage `--interp`.
  L'ancien runtime compact `targets/megadrive/runtime/md.c` garde son signalement `md_seen` pour ses
  tests unitaires mais n'est plus généré.
- (c) **Conforme** : `--target desktop` passe par le même runtime complet et le même émetteur 68000
  par régions que `pc`/`aka` (`generate_full_native`, `cpu/m68k/emitter.cpp:108,670-685,984-989`) ;
  son hôte sans SDL `md_host` utilise `md_full_code.c`. `cov_loop_md` cible `desktop` contrôle sur la
  fixture à deux blocs séparés qu'au moins 2 régions sont émises (`static void r_N(`) et qu'aucun
  `switch (m->pc)` n'est produit ; `test_megadrive_e2e.py` et les tests `md_port_end_to_end`,
  `m68k_forms_md` et `megadrive_m68k_end_to_end` comparent au `--interp`. `--target meta` reste
  refusé par la matrice de capacités.
- (d) **Conforme** : le `decode()` local du profil compact est supprimé ; `megadrive/generator.cpp`
  passe tous ses modes (desktop, pc, aka) par le traducteur commun `recompiler/src/cpu/m68k/emitter.cpp`
  (`m68k::emit_m68k`) et le traducteur Z80 commun (`z80tr::emit_ram_code`). L'exception datée du
  test est retirée : `one_translator_per_processor` vérifie l'absence de tout décodeur local
  68000 hors `cpu/m68k/emitter.cpp` ; le contrôle échouait avant retrait de l'exception
  (« stale dated exception »), puis passe avec 11 processeurs vérifiés.
- (e) `bench_platforms.py:1071-1097` construit le banc via `--target pc` et la couverture ; référence
  `bench_reference.json:29-31` (30,21). Test : `bench_md`.
- (f) Le générateur ne prend que des têtes de couverture (`each_cov_head`/`kStart`) ; le traducteur
  commun `cpu/m68k/emitter.cpp` ne décode que les graines (`select`) ; aucune marche de branches ni
  de vecteurs. Test : `cov_loop_md` (cibles `pc` et `desktop`).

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
- (e) **Conforme** : `bench_pcecd` (`bench_platforms.py`) construit un disque synthétique de quatre
  secteurs dont l'IPL charge le secteur 2 en RAM CD `$4000`, puis un harnais CPU seul (sans trame ni
  VDC) qui démarre sur la boucle de calcul de 8 instructions en RAM CD ; K=64/192, budget calibré à
  la sortie de boucle, état comparé à l'interpréteur. Référence `bench_reference.json` : 14,50
  instructions hôte par instruction invitée (interpréteur 58,75). Déclaré dans la boucle CTest
  `memscan/tests/CMakeLists.txt` ; test `bench_pcecd`.
- (f) Générateur limité aux têtes ; test `cov_loop_pcecd` (`cov_loop.py:138-157`).

### SG-1000, Master System, Game Gear, MSX

- (a) Lecteur Z80 commun `recompiler/src/system/sg1000/generator.cpp:123-185` : en-tête v1
  (`:137-140`), `parse_cov_line` (`:168-183`), filtre `kStart` (`:181-183`). Tests :
  `cov_loop_sg1000`, `cov_loop_sms`, `cov_loop_gg`, `cov_loop_msx` ; `cov_loop_sms_bank` vérifie en
  plus deux banques au même PC (`memscan/tests/cov_loop.py:482-535`).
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

- (a) `m0boy/recompiler/src/system/neogeo/generator.cpp:44-104` : en-tête v1 exigé (`:72-79`),
  `each_cov_line` (`:80-97`), filtre `code()` + `kStart` (`:92`). Test : `cov_loop_neogeo`, y compris
  le refus d'un profil sans en-tête v1 (`refuses_non_v1`).
- (b) `m0boy/targets/neogeo/runtime/neogeo.c:135-170` : en-tête `neogeo` (`:18`), manques 68000
  (`:135-147`), Z80 ROM (`:162-169`) et Z80 RAM (`:150-159`). Test : `cov_loop_neogeo`.
- (c) Régions 68000 : `recompiler/src/cpu/m68k/emitter.cpp:108`, `:670-685`, `:984-999` ;
  Z80 son par le traducteur Z80 commun `system/neogeo/z80_emitter.cpp:218-270` et
  `cpu/z80/translate.cpp:330-360`. Tests : `ng_port_end_to_end`
  (`tests/test_ng_port.py:173-185` : ligne d'état, `state_hash`, image et son égaux au `--interp`),
  `m68k_forms_ng` (`neogeo_native_parity`), `cov_loop_neogeo`.
- (d) `generator.cpp:146` appelle `m68k::emit_m68k_banked` (traducteur commun
  `cpu/m68k/emitter.cpp`), `z80_emitter.cpp:265` appelle `z80tr::translate` ;
  `test_one_translator.py:27-30` et `:18-22`. Test : `one_translator_per_processor` ; l'unicité
  globale du traducteur 68000 est désormais vérifiée sans réserve.
- (e) `bench_platforms.py:1187-1275` ; références `bench_reference.json:35-40` : Z80 son 21,19
  (`bench_neogeo`), 68000 21,61 (`bench_neogeo68k`). Tests : `bench_neogeo`, `bench_neogeo68k`.
- (f) `read_starts` ne fait aucune marche : seulement les lignes `kStart` (`generator.cpp:80-97`) ;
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

- (a) `m0boy/recompiler/src/system/wonderswan/generator.cpp:99-110` : en-tête v1 exigé (`:102-106`),
  `each_cov_head` (`:107-109`). Test : `cov_loop_ws`, y compris le refus d'un profil sans en-tête v1
  (`refuses_non_v1`).
- (b) `m0boy/targets/wonderswan/runtime/ws_cpu.c:9-25` : en-tête `ws`, `m0_cov_add_v1` avec `@pc` et
  `~cs` (4 chiffres). Test : `cov_loop_ws`.
- (c) Régions : `system/wonderswan/emitter.cpp:569-585` (sélection), `:620-638` (découpage),
  `:720` et `:1642` (émission). Tests : `wonderswan_end_to_end` (`tests/test_ws_e2e.py:74-90`,
  `run_hash`/`state_hash`/image/RAM = interpréteur et `--interp`, `:146-152` pour le port) et
  `wonderswan_random` (`tests/test_ws_random.py:212-216`).
- (d) Traducteur V30MZ unique `system/wonderswan/emitter.cpp`, appelé par `generator.cpp:112` ;
  `test_one_translator.py:33`. Test : `one_translator_per_processor`.
- (e) `bench_platforms.py:1315-1394` ; références `bench_reference.json:44-49` (47,32 pour `ws`, 26,44 pour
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
  (`tests/test_dos_e2e.py:114-141` : en-tête v1, `# rom`, reconstruction, aucun manque résiduel).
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

Section corrigée à la relecture : le relevé initial a été fait dans une copie sans femto8 à côté.

- (a) et (f) **Impossible** : la cartouche est du Lua texte compilé en entier par `p8c` ; il n'y a ni
  code binaire invité à couvrir ni mélange code et données à analyser.
- (b) **Sans objet** : le programme généré n'a pas de repli interprété, donc rien à restituer.
- (c) **Non conforme** : une fonction C par fonction Lua et pas d'option `--interp`. La comparaison à
  femto8 existe : `pico8_native_end_to_end` (empreinte d'écran, 1/1 le 28 décembre, enregistré quand
  femto8 est présent) et `memscan/tests/pico8_desync.py` (600 trames par scénario, lancé à la main).
- (d) **Conforme** : `p8c.c` est l'unique compilateur ; `one_translator_per_processor` vérifie
  `int p8c_main(` dans `system/pico8/p8c.c` et son appel par `system/pico8/generator.cpp`.
- (e) **Non conforme** : aucun coût consigné. La mesure est possible (instructions hôte par opcode Lua
  exécuté, comptés par la VM de femto8).

## Manques comblés

1. **Valeurs de référence désynchronisées de la doc** (coût : documentation) — comblé le 28 décembre 2026.
   Vérification : `bench_reference.json` porte `snes=60.0` (`:26-28`), `ws=47.32` (`:44-46`),
   `ws_port=26.44` (`:47-49`) — et non 47,32 comme l'indiquait ce relevé — et `dos_com=228.15` (`:53-55`).
   `CONVENTIONS-PLATEFORMES.fr.md` (tableaux de conformité et de coûts, état WonderSwan), `CONFORMITE-PLATEFORMES.fr.md`
   et `PERFORMANCES-PLATEFORMES.fr.md` sont alignés sur le JSON, avec `bench_ws_port` et `bench_dos_com` cités.
   Contrôle : `ctest -R 'bench_(snes|ws|ws_port|dos_com)$'` (les valeurs mesurées restent dans la tolérance de 25 %
   du JSON, qui n'est pas modifié).

2. **`head_limit` trop permissif** (coût : test) — comblé le 28 décembre 2026.
   `cov_loop.py` exige désormais `count == len(rows)` : exactement 0 instruction traduite depuis la
   couverture vide (`head_none`, ou refus « no instruction start ») et exactement 1 depuis une seule
   tête (`head_one`) ; il ne se contente plus de `count <= len(rows)`. Les 19 tests `cov_loop_*`
   (`gb`, `gbc`, `nes`, `snes`, `md`, `pce`, `pcecd`, `sg1000`, `sms`, `sms_bank`, `gg`, `msx`,
   `neogeo`, `ngp`, `ws`, `vectrex`, `dos`, `meta`, `pokitto`) passent.

3. **En-tête v1 non validé par deux générateurs** (coût : petite validation) — comblé le
   28 décembre 2026. Neo Geo (`system/neogeo/generator.cpp:72-79`) et WonderSwan
   (`system/wonderswan/generator.cpp:102-106`) exigent désormais `is_cov_header` ; un profil
   remplacé par un en-tête `# m0boy.<plateforme>.coverage.v2` est refusé (`Expected a deepeel coverage
   v1 file`). Contrôle ajouté à tous les `cov_loop_*` (`cov_loop.py:160-171`, appelé à `:412`) ; avant
   correction `cov_loop_neogeo` et `cov_loop_ws` échouaient sur « accepted a coverage file without the
   deepeel v1 header », ils passent après avec les deux générateurs reconstruits.

4. **Banc GBC non spécifique** — comblé le 28 décembre 2026. `bench_gbc` utilise désormais un banc
   CGB dédié (cartouche CGB-only, cible `pc --cgb`, boucle en banque WRAM 1, GDMA VBlank vers la
   banque VRAM 1) et sa propre référence `53,19` (interpréteur `158,15`), mesurée par
   `bench_platforms.py gbc` ; `cov_loop_gbc` passe en cible `pc --cgb` sur une fixture CGB-only qui
   écrit les banques WRAM/VRAM et lance un GDMA. Contrôle : `cov_loop_gbc` (`1` ligne initiale,
   `36` manques compilés, aucun manque restant, `--interp` identique) et `bench_gbc --check`.

5. **Couverture de test incomplète pour `cov_loop`** — comblé le 28 décembre 2026. La liste blanche
   d'opcodes DOS (`declined`) est supprimée : `cov_loop_dos` exige zéro manque restant. Tous les
   `cov_loop_*` comparent désormais aussi les empreintes du passage `--interp` du même hôte ; un
   nouveau CTest `partial_cov_read` (`memscan/tests/partial_cov_read.py`) fait relire par deepeel un
   `*.partial.cov` de la forme écrite par `m0_partial_cov.h` et vérifie l'annonce et la conservation
   de l'octet marqué. Contrôles : les 19 `cov_loop_*` passent (dont `dos` : 7 lignes initiales,
   47 manques compilés, aucun manque restant, `--interp` identique) et `partial_cov_read` passe
   (0x150 conservé code naturel).

6. **`test_one_translator.py` incomplet** (coût : petit script) — comblé le 28 décembre 2026.
   Le script inclut les sources `.c`, ajoute `pico8` (`system/pico8/p8c.c`, entrée `int p8c_main(`,
   appel `system/pico8/generator.cpp`) à la table (11 processeurs vérifiés) et cherche toute fonction
   locale de décodage d'opcodes 68000 hors du traducteur commun. Sur l'état du dépôt il échouait
   avec `68000: local opcode decoder in system/megadrive/generator.cpp` (manque 12) ; ce doublon
   avait alors été déclaré par une exception datée, retirée au manque 12 une fois le décodeur local
   supprimé. Sortie actuelle : `one translator per processor: 11 processors checked`, code 0.

7. **Game Boy/GBC : `state_hash` non comparé à l'interpréteur** — comblé le 28 décembre 2026.
   Comparaison ajoutée : `meta_target_e2e` compare `state_hash` des builds précis et Thumb précis au
   profil `--interp` et à l'oracle `--interp` de chaque variante (`test_meta_target_e2e.py:573-581`),
   `meta_cgb_e2e` compare `run_hash` et `state_hash` des builds précis/rapide à `--interp`
   (`test_meta_cgb_e2e.py:43-50,186-197`). Avant correction, `meta_target_e2e` échouait sur le build
   précis (`209155da21bb8a6f` contre `86afd66ba41c4d24`) : diagnostic par instrumentation du rappel
   VBlank (frames 1 à 260) montrant le TIMA paresseux (08 contre 00) et `gbr.pc` au milieu d'une
   instruction sur 61 trames, sans autre écart. Le harnais matérialise désormais TIMA
   (`gbl_io_rd(0x05)`) avant le mélange et n'inclut plus `gbr.pc` dans `state_hash`
   (`targets/meta/host/gbl_host.c:78-82,783-795`) ; les builds précis passent, le build rapide reste
   hors comparaison (drapeaux morts). `meta_target_e2e` et `meta_cgb_e2e` passent.

8. **Game Boy/GBC : marche d'octets rtcode dans `m0recomp`** — comblé le 28 décembre 2026.
   `load_rtcode` (`meta_emitter.cpp`) prend le `pc` de chaque ligne rtcode v1 comme seule tête ;
   le parcours des octets par `op_length` est supprimé. `build.cpp` transmet toujours l'archive
   `.rtcode` de deepeel, mais chaque ligne ne désigne qu'un départ. Le nouveau CTest
   `gb_rtcode_heads` (`m0boy/tests/test_gb_rtcode.py`) échouait avant le correctif (« one rtcode
   line compiled 2 instructions, expected 1 ») et passe après : une ligne `c000 3e4218fe` ne
   compile que `c000`, deux lignes contiguës `c020`/`c022` compilent les deux départs fournis.

9. **PC Engine CD : aucun coût consigné** — comblé le 28 décembre 2026. `bench_platforms.py`
   gagne `bench_pcecd` sur le disque synthétique à quatre secteurs (IPL chargeant le secteur 2 en
   RAM CD `$4000`) avec une boucle de calcul de 8 instructions en RAM CD et un harnais CPU seul
   (K=64/192, sortie de boucle calibrée) ; référence `14,50` (interpréteur `58,75`) ajoutée à
   `bench_reference.json`, CTest `bench_pcecd` déclaré dans memscan/tests/CMakeLists.txt. Contrôle :
   `bench_platforms.py ... pcecd` donne 14,50 et compare l'état natif/interpréteur.

10. **Mega Drive compact : pas de restitution v1 des manques** — comblé le 28 décembre 2026
    (le profil compact a ensuite été retiré de la génération au manque 11). Le profil compact copie `m0_partial_cov.h` dans son projet ; `md_run_interp` appelle `md_seen`
    et écrit l'en-tête `# deepeel md coverage v1` puis chaque instruction interprétée via
    `m0_cov_add_v1`. `m0recomp` accepte `--coverage` sur `--target desktop`, et `cov_loop_md` fait
    désormais tourner aussi une fixture compacte `md_desktop` (profil sans liste blanche). Contrôle :
    `cov_loop_md` passe (pc : 8 lignes/16 manques ; desktop : 18 lignes/13 manques, aucun manque
    restant, `--interp` identique) et `test_megadrive_e2e.py` passe. `--target meta` reste refusé par
    la matrice de capacités.

11. **Mega Drive compact : traduction sans régions** — comblé le 28 décembre 2026. `--target
    desktop` est routé dans `generate_full_native` (runtime complet partagé et émetteur 68000 par
    régions `cpu/m68k/emitter.cpp`) avec un hôte sans SDL `md_host` (`targets/megadrive/host/md_host_full.c`) ;
    le profil compact n'est plus généré (son runtime `md.c` reste pour les tests unitaires).
    `cov_loop_md` cible `desktop` vérifie sur la fixture à deux blocs séparés : 2 régions émises et
    aucun `switch (m->pc)` ; `cov_loop_md` et `test_megadrive_e2e.py` passent. `md_ssf2_chain.py`
    attend désormais que `desktop` accepte la cartouche bancée au lieu de la refuser.

12. **Mega Drive : second traducteur 68000** — comblé le 28 décembre 2026. Le `decode()` local et
    toute la branche compacte du générateur sont supprimés ; tous les modes Mega Drive passent par
    `cpu/m68k/emitter.cpp` (`m68k::emit_m68k`). L'exception datée de `test_one_translator.py` est
    retirée ; avec le décodeur supprimé mais l'exception encore là, le test échouait sur
    « stale dated exception for system/megadrive/generator.cpp », puis passe après :
    `one translator per processor: 11 processors checked`. Contrôles rejoués :
    `cov_loop_md` (pc + desktop) et `test_megadrive_e2e.py` verts.

## Manques classés du plus petit au plus gros

13. **PICO-8 : oracle hors du programme généré, coût non mesuré** — comblé le 29 décembre 2026 pour les tests : CTest
    `pico8_desync` (comparaison à femto8) et `bench_pico8` (30,92 instructions hôte par opcode Lua : calcul 7,33,
    tables 54,50), déclarés quand femto8 est présent. Pas d'option `--interp` : femto8 reste la référence.

## Remarques hors manques

- Les points (a), (b), (f) de PCE CD, DOS, Vectrex et Cortex-M0+ lisent/écrivent la v1 sans jeton `@/~`
  dans leurs hôtes (`cov_loop.py:381-384` les marque `no_tokens=True`) : les jetons sont facultatifs
  dans le format commun (`deepeel_cov.h:6-9`).
- Les commentaires de `system/snes/emitter.cpp:7-15` et `system/ngp/generator.cpp:134-137` parlent
  encore de « walk » ; le code de sélection correspondant ne décode que la couverture
  (`snes/emitter.cpp:469-484`, `ngp/emitter.cpp:1031-1039`).
