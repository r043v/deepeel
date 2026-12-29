# Recompilation 68000 — contexte permanent

Ce fichier suffit pour reprendre après une remise à zéro. Ne lire que lui et les sources qu’il cite : ni le
[journal](RECOMPILATION-M68K-JOURNAL.fr.md), ni les autres documents, ni l’historique git.

## Économie

- **Git, le strict nécessaire.** Au début `git pull --rebase` dans `/home/m/dev/memscan` (`master`) et
  `/home/m/dev/m0boy` (`main`). À la fin, commit, `git pull --rebase`, `git push` dans les deux. Aucun clone, worktree,
  copie, `/tmp` ni branche. Signature `Co-Authored-By: GLM <noreply@z.ai>`. Des modifications non commitées trouvées
  au début sont les tiennes : finis-les avant le `pull`.
- **Tests ciblés**, une fois, quand le code est écrit. Sortie longue : la rediriger et n’en lire que les échecs.
- **Pas d’attente.** Aucun rejeu de film TAS ni contrôle de plus de cinq minutes.
- **Une étape, puis pause.** Un bloc par étape. Mettre à jour ce fichier (moins de 80 lignes), 5 à 10 lignes au
  journal, commiter, pousser, le dire et s’arrêter.

## État au 29 décembre 2026

M0 à M2bis, M4 et M5 sont faits (rejeu des films TAS de M5 à faire après M3, par d’autres). **M6 est en cours et passe
avant la fin de M3.** Coûts à ne pas faire reculer (instructions hôte par instruction invitée) : `bench_md` 29,52,
`bench_neogeo68k` 21,61.

## Prochaine action : M6, blocs masqués des crédits (ligne 3 du tableau)

M3, demande 1 ($C11432) faite dans m0boy 1c29444b, avec son et chargement de sauvegarde.
Top Hunter neutre concorde sur les cinq domaines initiaux de 282 à 1500. La demande 2 ($C1149A)
reste à traiter en M3 avec une capture qui l’exerce. Écarts dès 282 sur clocks, lspc, sram, zram et z80_regs.
Oracle : deepeel desync events --exec et NG_HLE_TRACE=1. La garde M6 est ébauchée localement
dans tests/test_neogeo_bios_bytes.c, à revoir et brancher au dernier bloc.

## M6, blocs restants

`../m0boy/targets/neogeo/runtime/neogeo_bios_hle.c` pose encore dans son image des instructions 68000 **identiques au
BIOS SNK**, sur un dépôt public, contre la règle « aucun octet du BIOS ». Les récrire en C et supprimer les tableaux.

**Méthode** (modèle : `bios_routine()`, `bios_video()` dès qu’il y a des mots d’extension ou des accès VRAM,
`controller_setup()` pour la purge) :

- Une instruction invitée par appel, selon le PC : mêmes registres, drapeaux (`ng_bios_hle_sr`/`set_sr`), pile,
  accès et cycles. Les interruptions tombent ainsi au même endroit. Ne jamais dérouler une boucle d’un seul coup.
- **Chaque cas nomme l’adresse suivante** (`next`) : un `lea abs.l`, un `move #imm,d16(An)` ou un `move.b d0,abs.l`
  fait 6 octets. Une adresse fausse tombe au milieu de l’instruction, sur les zéros de l’image : `NG_HLE_TRACE=1`
  le montre (`no hook` à ces PC).
- `ng_bios_hle_video_write(m, décalage, valeur)` : 0 adresse, 2 donnée, 4 modulo (`video_port_write()` l’encapsule).
- Servi seulement si `!h->keep_rom` (en mode différentiel, le vrai BIOS s’exécute).
- Les tableaux se suivent **sans ligne vide** : supprimer exactement le tableau, son commentaire et son `memcpy`.

**Vérifier** : lancer avant et après la modification, et comparer les deux sorties (elles doivent être identiques) :
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6`
(dix domaines de 282 à 800, code attendu 0). Puis, après un `ninja -C build-nolto` complet (un `m0recomp` non relié
fait échouer `m68k_flow`), `ctest --test-dir build-nolto -R 'neogeo|^ng_|m68k_flow'`.

| Ordre | Bloc, tableaux | Octets | Exécuté par le scénario |
|---|---|---:|---|
| 3 | **jamais lues** (masquées par des interceptions C) : `credit_after_cb`, `credit_11836`, `credit_12912`, `credit_129c6`, `credit_121c6`, `credit_12be6` | 430 | non : supprimer |

Un bloc « jamais exécuté » demande un test à lui (`tests/test_neogeo_credits.c` pour les crédits) : vérifier qu’un
chemin du HLE l’atteint ; sinon le supprimer. Une table de données se lit depuis un tableau C (`launch_dispatch_table`).

Fait le 29 décembre : purge des manettes `$C18462`, attentes `$C1870C` et `$C184EC`, table aléatoire `$C04200`
(table maison, celle du BIOS quand une image est chargée), bloc vidéo (`$C13A3C`, FIX_CLEAR `$C1835E`, LSP_1ST
`$C1839A`, boucle `$C18392`, appels du logo `$C17F62`), bloc son (`$C11F94`, `$C11FB2`, lecture du bus par
`ng_bios_hle_peek`), en-tête de cartouche (`$C121D6`, `$C122D8`, `$C12322`, `hle_bus_read`/`hle_bus_write`),
lancement 1/2 (`$C112D2`, `dispatch_call` et sa table de sept entrées, `$C11396`),
lancement 2/2 (m0boy `f1a750b1`, `bios_launch_return`, test `neogeo_launch`). Le chemin hors scénario
vers `$C11612` est testé jusqu’à l’appel seulement.
Menu et transfert au jeu (m0boy `b97cfc94`, $C111EA et $C11286) convertis en C, 230 octets retirés.
Crédits (m0boy `77fffc42`) : 166 octets retirés, appels et retours de SYSTEM_IO vérifiés dans `neogeo_credits`.

**Dernière étape de M6, la garde** : un CTest qui échoue, BIOS présent, si l’image HLE reprend 16 octets consécutifs
du BIOS. Ne plus ajouter de bloc recopié.

## Règles techniques

- Le mode fidèle reste sélectionnable et sert d’oracle. Aucun comportement propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).
