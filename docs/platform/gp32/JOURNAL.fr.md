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
