# Recompilation 68000 — contexte permanent

Ce fichier suffit pour reprendre après une remise à zéro. Ne lire que lui et les sources qu’il cite : ni le
[journal](RECOMPILATION-M68K-JOURNAL.fr.md), ni les autres documents, ni l’historique git.

## Économie

Tes jetons sont rares : tout ce qui ne fait pas avancer le code de l’étape est à éviter.

- **Git, le strict nécessaire.** Au début `git pull --rebase` dans `/home/m/dev/memscan` (`master`) et
  `/home/m/dev/m0boy` (`main`). À la fin, commit, `git pull --rebase`, `git push` dans les deux. Aucun clone, worktree,
  copie, `/tmp` ni branche. Pas d’inspection des commits passés. Signature `Co-Authored-By: Codex <noreply@openai.com>`.
  Des modifications non commitées trouvées au début sont les tiennes : finis-les et commite-les avant le `pull`.
- **Tests ciblés.** Seulement ceux qui couvrent le code modifié, une fois, quand il est écrit. Ni suite complète, ni
  relance d’un test déjà vert, ni variante de test sans code nouveau. Sortie longue : la rediriger dans un fichier et
  n’en lire que les lignes d’échec.
- **Pas d’attente.** Aucun rejeu de film TAS ni contrôle de plus de cinq minutes. S’il en faut un, écrire sa commande
  sous « À vérifier à part » et continuer : d’autres s’en chargent.
- **Une étape, puis pause.** Étape finie ou bloquée : mettre à jour ce fichier (le garder sous 80 lignes), ajouter
  5 à 10 lignes au journal, commiter, pousser, le dire et s’arrêter.

## État au 29 décembre 2026

| Étape | État |
|---|---|
| M0, M1, M2, M2a, M2bis | faits |
| M4, portage commun (appels directs, registres locaux) | fait sur MD et Neo Geo, mesuré |
| **M5, temps natif** | Saturn, MD et Neo Geo faits sur fixtures, TAS à vérifier après M3 |
| M3, fidélité (Top Hunter HLE diverge du vrai BIOS) | requête 1 corrigée, logo divergent |

Coûts de référence, instructions hôte par instruction invitée : `bench_md` 29,52 (portage 28,50), `bench_neogeo68k`
21,61 (portage 21,45). Un recul se consigne et s’explique.

## Prochaine action

**M3, fidélité Neo Geo.** Corriger le choix des tuiles dans `logo_finish_setup` sans embarquer
de données du BIOS. Examiner comment déduire leur disposition depuis les ressources de la cartouche.
À f285, les 208 pixels différents (624 octets) coïncident tous avec 40 cellules contrastées du BIOS.
`build-nolto/deepeel desync events output/m3logo/real.dsy --first-frame 285 --compare-sprites output/m3blank/he.dsy`
donne le détail (output/m3blank/sprite-report.txt). Côté HLE, 72 cellules lues, toutes transparentes.
VRAM f284, 116 octets différents. WRAM identique jusqu’à f285 puis 29 octets différents f286
($C1803C, premier tick pair). Temps approximatif, avance de 3 930 cycles à $C17E66 à isoler.
Reproduire sans TAS avec `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3boot`.

Neo Geo terminé sur `BRA.S -2` en ROM P fixe après les vecteurs. Oracle `NG_M68K_COUNTED=1`,
capture `NG_WAKE_TRACE` de `test_ng_wake`, comparaison via `tests/ng_wake_desync.py`.

Mega Drive terminé sur `BRA.S -2` recompilé dans les 512 premiers Kio fixes. Oracle
`MD_M68K_COUNTED=1`, capture `MD_WAKE_TRACE` de `test_megadrive_full_bus`, comparaison via
`tests/md_wake_desync.py`. Régénérer les projets pour bénéficier du changement.

Saturn terminé sur `BRA.S -2` en RAM sonore. Oracle `SATURN_SND_COUNTED=1`,
capture `SATURN_WAKE_TRACE` du test `saturn_sound_cpu_test`, comparaison via `tests/saturn_sound_desync.py`.

## Règles techniques

- Le mode fidèle reste sélectionnable et sert d’oracle. Aucun comportement propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).

## À vérifier à part

- Rejeu des films TAS (critère de M5, avec M3) : à faire après M3, hors de tes sessions.
