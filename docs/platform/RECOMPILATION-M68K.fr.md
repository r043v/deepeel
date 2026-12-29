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
| M3, fidélité (Top Hunter HLE diverge du vrai BIOS) | synchronisé jusqu’à f748, sortie du logo à traiter |
| **M6, HLE sans octet SNK** | à faire, juste après la purge de M3 |

Coûts de référence, instructions hôte par instruction invitée : `bench_md` 29,52 (portage 28,50), `bench_neogeo68k`
21,61 (portage 21,45). Un recul se consigne et s’explique.

## Prochaine action

**M3, fidélité Neo Geo.** Comparer la purge de SYSTEM_RETURN ($C18462) après le logo avec desync events.
Trace euro output/m3hold8/real.dsy f742–752, écriture $C184F8 vers $10F2EC à f749.
m0boy 42ffb39f, output/m3phase8/{real,hle}.dsy : cinq domaines identiques f282–748.
Premier écart WRAM f749 15 octets (+f2ec), PC f750 2, VRAM f750 239 (+e040). Image et entrées identiques jusqu’à f750.
Entrée euro $122 au cycle 56756274, vérifiée avec NG_BOOT_NOFRAME=1 et desync events --exec.
Reproduire sans TAS avec `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3boot`.

Neo Geo terminé sur `BRA.S -2` en ROM P fixe après les vecteurs. Oracle `NG_M68K_COUNTED=1`,
capture `NG_WAKE_TRACE` de `test_ng_wake`, comparaison via `tests/ng_wake_desync.py`.

Mega Drive terminé sur `BRA.S -2` recompilé dans les 512 premiers Kio fixes. Oracle
`MD_M68K_COUNTED=1`, capture `MD_WAKE_TRACE` de `test_megadrive_full_bus`, comparaison via
`tests/md_wake_desync.py`. Régénérer les projets pour bénéficier du changement.

Saturn terminé sur `BRA.S -2` en RAM sonore. Oracle `SATURN_SND_COUNTED=1`,
capture `SATURN_WAKE_TRACE` du test `saturn_sound_cpu_test`, comparaison via `tests/saturn_sound_desync.py`.

## M6 — récrire ce que le HLE a recopié du BIOS

`../m0boy/targets/neogeo/runtime/neogeo_bios_hle.c` pose dans son image des instructions 68000 **identiques au BIOS
SNK** (environ 2 Ko sur un dépôt public), contre la règle « aucun octet du BIOS ». Les récrire en C côté hôte, comme
les autres services, puis supprimer les tableaux. Un bloc par étape, vérifié avec `deepeel desync` contre le BIOS
fourni localement (WRAM, VRAM, image, entrées ; les cycles seulement s'ils sont visibles du jeu).

- [ ] lancement du jeu et aiguillage : `handoff_*`, `dispatch_*`, `sub_*`, `handler_*`, `menu_*` (~900 o)
- [ ] crédits : `credit_*` (~430 o)
- [ ] lecture de l'en-tête de cartouche : `scan_121d6`, `header_*` (~410 o)
- [ ] vidéo : `vram_*`, `fix_clear_code`, `logo_clear` (~190 o)
- [ ] son : `sound_11f94` (~126 o)
- [x] attentes : `$C1870C` (VBlank) et `$C184EC` (délai) en C, une instruction à la fois (29 décembre)
- [x] manettes : la purge `$C18462` (`purge_code`) est en C (29 décembre)
- [x] table aléatoire `$C04200` : table maison, celle du BIOS quand une image est chargée (décision du 29 décembre)
- [ ] garde : un CTest qui échoue, BIOS présent, si l'image HLE reprend 16 octets consécutifs du BIOS

Ne plus ajouter de bloc recopié. Un jeu qui lit directement une adresse du BIOS se traite au cas par cas.

## Règles techniques

- Le mode fidèle reste sélectionnable et sert d’oracle. Aucun comportement propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).

## À vérifier à part

- Rejeu des films TAS (critère de M5, avec M3) : à faire après M3, hors de tes sessions.
