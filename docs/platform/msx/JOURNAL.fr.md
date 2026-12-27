# MSX : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 0.46.0

J4 (début) : `--jobs 2` sur MSX. Le runtime MSX est recompilé une seconde fois
(`dp_msx_backend2`, symboles préfixés `dp_msx2_`) ; l'explorateur Sega/MSX lit
l'état de mapper, l'observateur et le test de trappe BIOS via le backend
(`msx_info`/`msx_observe`/`msx_bios_trap`) au lieu de singletons. Le repli
mono-cœur `jobs_capped` n'existe plus pour MSX ; `test_sega_jobs` compare le
parcours à 2 instances au parcours mono-cœur.

## 0.194.0 : MSX, ports V9938 signalés (2026-11-04)

- Le rapport `deepeel z80 explore msx` ajoute `MSX2 V9938 ports` quand le programme écrit sur `$9A`
  (palette) ou `$9B` (registre indirect) : un jeu MSX2 n'est plus silencieusement pris pour MSX1.
- Observation des écritures seulement ; le V9938 (modes graphiques, blitter, palette) n'est pas émulé.
  Fixture `fix_msx_v9938`, test `msx_v9938_ports`.

## 0.249.38 (MSX : débordement de pile dans le défilement texte)

Un run prolongé de Gradius 2 (MSX, ROM hors dépôt) mourait par `stack smashing detected` : le runtime MSX amont lit la
largeur de ligne dans `LINLEN` (RAM, modifiable par le jeu) et `text_scroll` la range dans un tampon de 40 octets.
`cmake/dp_msx_instrument.cmake` borne désormais cette largeur à 40 dans la copie instrumentée (la source m0boy reste
intacte). Les 172 tests passent ; le run de Gradius 2 repart sans le crash (observation de l'outil, non conclue ici).

## J13 — MSX Gradius 2 (ROM hors dépôt)

Run `z80 explore msx … --max-total 1000000000` (observations de l'outil, RAM à zéro, BIOS partiel simulé). Arrêt sur la
limite de pas, **pas** sur l'épuisement : 1 040 000 000 pas, 31 773 chemins (10 646 forks de branche, 24 501 forks
d'IRQ), `exec_outside` 809 630 474 pas, 4 172 494 écritures dans des octets déjà exécutés (premier à `$A163`), 1 492
états restants. Ce run a révélé le débordement de pile corrigé en 0.249.38.

Sonic (MD, `--unbounded`) : le run a été interrompu avant tout rapport (limite externe) ; reprise de spool corrigée en
0.249.39, aucun chiffre retenu. J13 reste ◐.

## Contre-vérification de l'audit (m0boy)

Les sprites TMS9918 transparents ou hors écran lèvent la coïncidence
([sms-msx-conformite](../../audits/sms-msx-conformite.fr.md)).
