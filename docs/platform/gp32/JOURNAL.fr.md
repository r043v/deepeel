# GP32 : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## GP32 — exécution ARMv4T (23 décembre 2026)

L’exploration GP32 exécute désormais les instructions ARM et Thumb avec
le nouveau cœur partagé de m0boy. La MMU et les caches restent propres à la GP32.

## GP32 — analyse ARM 32 bits (23 décembre 2026)

Les branches et les appels indirects utilisent le décodeur ARMv4T commun.
Une paire MOV LR, PC suivie d’un transfert ne forme un appel que si les
deux conditions concordent. Les encodages ARMv5 de BLX sont écartés.
La propagation des constantes suit aussi les décalages par registre et les
opérations logiques et multiplications Thumb à opérandes connus.

## GP32 — analyse Thumb ARMv4T (23 décembre 2026)

L’analyse de flux utilise le décodeur commun de m0boy. Elle écarte désormais
les 112 variantes de BX dont les trois bits bas ne sont pas tous nuls.

## Les longues sessions se voient avancer (0.614.3, 24 décembre 2026)

- Les pas des sessions « attract » et des films ont leur propre budget. La ligne de progression ne les comptait pas :
  pendant les dernières minutes, elle répétait le même nombre et la commande semblait figée (GP32, Her Knights). Elle
  affiche maintenant `session steps` à part, et la vitesse compte les deux.

## Audit GBA/GP32 et contexte permanent (27 décembre 2026)

Audit demandé avant reprise : état des dépôts, code, tests et limites. Le
résultat et la prochaine action sont dans le
[contexte permanent GBA/GP32](PLAN.fr.md#contexte-permanent).

- memscan local : `master` `6679269b`, 8 commits d'avance et 102 de retard
  sur `origin/master` `83103eea` (base `6b6bf015`). Les travaux GBA V28–V35
  sont non commités dans l'arbre de travail, avec `src/mach/gba_video/`,
  `tools/gba_profile/`, `tests/gba_video_choice.py`, les fixtures et les docs
  GBA. `src/mach/ws_machine.c`, `tools/gp32_profile/replay.c` et
  `test_direct.py` sont déjà identiques à `origin/master` (doublons locaux).
- m0boy local : `main` `b4c4baf2`, 202 commits de retard sur `origin/main`
  `e217a24e` ; la branche `gba-plan` `4c71848e` est 108 commits derrière.
  Le checkout local n'a pas les corrections amont GP32 `c9a23f91` (audio DMA
  fidèle par défaut), `5becd840` (boucle à cheval sur deux lignes de cache)
  et `fdc03456` (saut natif borné aux tours complets avant événement), ni la
  vidéo GBA amont V1–V5, le backend Vulkan commun ou `--no-pixels`.
- Contrôles exécutés depuis memscan avec le `build/` existant
  (`M0BOY_DIR=../m0boy`, `BUILD_GBA_VULKAN=ON`) :
  `ctest --test-dir build -R '^(arm_isa|core_gp32|core_gba|gba_video_choice|gp32_regs_parity|gba_regs_parity|arm_poll|gba_native_check|gba_live_native)$' --output-on-failure`
  donne 9/9 ; `core_outputs` passe ; `gba_regs_parity` vérifie 40 offsets
  sans manque ; `gp32_regs_parity` vérifie 12 bases sans manque ; la
  construction neuve de `tools/gp32_profile` passe `gp32_direct` et
  `gp32_waits` (2/2) contre `m0boy b4c4baf2`.
- Limites relevées : la capture vidéo GBA est un singleton et `gba_clone`
  n'appelle pas `video_setup`, donc `--video vulkan|compare` n'est validé
  qu'à `--jobs 1` ; `gba_regs_parity` lit encore le `gba_bus.c` de m0boy et
  non la copie vendoriée compilée par deepeel ; les fixtures GP32
  d'`origin/master` (cache line, arrondi, `--no-pixels`) n'ont pas tourné ici.
- Prochaine action : étape A du contexte permanent (réconcilier `memscan` et
  `m0boy` sans perdre V28–V35, puis revalider), avant l'étape 3 du portage
  ARM (retirer le comptage des cycles sur les chemins prouvés).

## Étapes A et B — réconciliation et premier mode port ARM (27 décembre 2026)

- **Étape A** : travaux GBA V28–V35 commités (`a0a457ff`) puis fusion de
  `origin/master` `83103eea` (`cf1dd374`, conflit de journal Saturn résolu en
  conservant les deux jeux d'entrées). m0boy `main` avancé de `b4c4baf2` à
  `origin/main` `c4716c7e` ; patches GBA V1–V32 appliqués (`59752549`,
  correction du compteur `gba_draw_line_calls` `699d0433` et patch V32
  `06b184e6`). Le runtime GBA vendorié `src/mach/gba_video/` est supprimé
  (`f82b56de`) et deepeel compile désormais m0boy ; `gba_regs_parity` lit le
  vrai `gba_bus.c`.
- **Étape B (socle)** : option `M0_ARM_PORT` (`--gba-port`, `--gp32-port`,
  `--arm-port`, m0boy `52141f4d`) ; le C généré ne débite plus de cycles
  (`run->budget`/`g->now`), les attentes invariantes avancent au prochain
  événement, les accès machine GBA restent comptés, une soupape de 4096
  retours fait avancer un événement pour les boucles sans attente reconnue.
  Le modèle fidèle reste le défaut et `M0_ARM_PORT_CLOCK` reste le témoin du
  modèle fidèle. Tests ajoutés dans `tools/gp32_profile/` (`940708a8`) :
  `port_exits.c`, `test_waits.py` et `test_gba_waits.py` vérifient l'absence
  de débit de cycles dans le C porté, les attentes invariantes, la soupape et
  l'égalité images/son avec le fidèle.
- **Résultats** : memscan 10/10 tests ciblés (dont `core_outputs`,
  `gba_video_choice`) ; m0boy 11/11 tests GBA ; `tools/gp32_profile` :
  `gp32_direct`, `gp32_waits` et `test_gba_waits.py` passés (modes fidèle,
  événementiel, horloge et port). Sur Pinball Dreams en HLE direct, trames
  11–20 depuis le checkpoint 10, le port GP32 reproduit les pixels et le
  `media.tsv` du fidèle (images, audio, EEPROM) avec 170 912 pas au lieu de
  13 341 600 ; la SDRAM finale diffère (état non garanti).
- **Limites restantes** : attentes ARM/itérées GBA et doubles/itérées GP32
  non encore portées en attente explicite ; accès périphériques GP32 non
  comptés hors soupape ; synchronisation HBlank/VBlank par défaut à porter ;
  validation longue j58 601–606 / j59 1800–2200 en mode port non encore faite.
  Prochaine action dans le [contexte permanent](PLAN.fr.md#contexte-permanent).
