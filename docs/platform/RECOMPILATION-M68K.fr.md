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

## Prochaine action : M3, le trou de lancement (`$C11432`)

L'image HLE ne tient pas les gestionnaires des entrées 1 et 2 de la table de lancement (`$C11432`, `$C1149A`) : après
SYSTEM_RETURN, le vrai BIOS exécute `$C11432` (`$10FD81`=2, son `$C1268A`, sauvegarde `$C123A8`/`$C1241E`), la HLE des
zéros jusqu'au `rts` de `$C116C4`. C'est l'écart des trames 749-750 (WRAM +f2ec, VRAM +e040, PC), et la raison pour
laquelle `menu_111ea` et `handoff_11286` semblent jamais exécutées. Les servir en C, instruction par instruction
(appelés `$C1268A`, `$C123A8`, `$C1241E`, `$C12506`, `$C1255A`, `$C131AA` ; tables `$C124E6` déjà en C, `$C1251E`,
`$C12572`, et `$C131B4`, binaire de la BCD donc calculable). Oracle : `deepeel desync events --exec` du vrai BIOS
contre la trace HLE (`NG_HLE_TRACE=1`), trames 748-752 puis au-delà ; le premier écart restant nomme le trou suivant.
Ensuite reprendre le tableau M6 dans l'ordre.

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
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6`.
Le script rend un code non nul à cause de l’écart connu de M3 (trame 749) : ne pas le traquer maintenant.
Puis, après un `ninja -C build-nolto` complet (un `m0recomp` non relié fait échouer `m68k_flow`),
`ctest --test-dir build-nolto -R 'neogeo|^ng_|m68k_flow'`.

| Ordre | Bloc, tableaux | Octets | Exécuté par le scénario |
|---|---|---:|---|
| 1 | lancement 2/2 : `sub_dispatch`, `handler_11174`, `handler_111a0`, `menu_17e26` ; donnée `sub_table` | ~260 | oui |
| 2 | `menu_111ea`, `handoff_11286` : exécutées dès que le trou `$C11432` est servi (sinon seulement par le `ng_set_pc(m, 0xc11286)` du menu HLE) | 230 | après M3 |
| 3 | crédits : `credit_apply`, `credit_1183c` | 166 | en partie (`test_neogeo_credits`) |
| 4 | **jamais lues** (masquées par des interceptions C) : `credit_after_cb`, `credit_11836`, `credit_12912`, `credit_129c6`, `credit_121c6`, `credit_12be6` | 430 | non : supprimer |

Un bloc « jamais exécuté » demande un test à lui (`tests/test_neogeo_credits.c` pour les crédits) : vérifier qu’un
chemin du HLE l’atteint ; sinon le supprimer. Les tables de données ne se servent pas instruction par instruction :
l’instruction qui les lit prend la valeur dans un tableau C (`launch_dispatch_table`, `header_slot_table`).

Fait le 29 décembre : purge des manettes `$C18462`, attentes `$C1870C` et `$C184EC`, table aléatoire `$C04200`
(table maison, celle du BIOS quand une image est chargée), bloc vidéo (`$C13A3C`, FIX_CLEAR `$C1835E`, LSP_1ST
`$C1839A`, boucle `$C18392`, appels du logo `$C17F62`), bloc son (`$C11F94`, `$C11FB2`, lecture du bus par
`ng_bios_hle_peek`), en-tête de cartouche (`$C121D6`, `$C122D8`, `$C12322`, `hle_bus_read`/`hle_bus_write`),
lancement 1/2 (`$C112D2`, `dispatch_call` et sa table de sept entrées, `$C11396`).

**Dernière étape de M6, la garde** : un CTest qui échoue, BIOS présent, si l’image HLE reprend 16 octets consécutifs
du BIOS. Ne plus ajouter de bloc recopié.

## Règles techniques

- Le mode fidèle reste sélectionnable et sert d’oracle. Aucun comportement propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).
