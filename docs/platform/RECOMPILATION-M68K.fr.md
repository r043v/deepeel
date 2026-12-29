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

M0 à M2bis, M4 et M5 sont faits (rejeu des films TAS de M5 à faire après M3, par d’autres). **M6 est terminé.
Reprendre M3.** Coûts à ne pas faire reculer (instructions hôte par instruction invitée) : `bench_md` 29,52,
`bench_neogeo68k` 21,61.

## M3, Top Hunter neutre euro, table aléatoire

Demandes 1 et 2 dans m0boy `1c29444b` et `b551dc36`. À 3054, les cinq écarts WRAM dès $105BE0
viennent des lectures de $C04200 à $C04204 par $002482. Le HLE autonome génère sa propre
permutation. Pour isoler la fidélité des services, charger aussi le BIOS local côté HLE
(`--bios …/neogeo.zip --bios-key euro --bios-hle euro`). Le code reste synthétique.
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel-m3sound ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m35500/boot --shared-rng`
contrôle les 21 domaines de 282 à 5500 (5 219 trames identiques). Sans cette option, conserver le test autonome jusqu’à 800.
Avec table commune, les cycles concordent à $C00444 et $C112D2 (4295), puis à $C11142 (4296).

À 4296, SYSTEM_INT1 ($C00438) est traité en C par `service_int1`. Les passages internes
de l’oracle à $C184F4 expliquent les premiers cycles différents. Reprise commune à $000F0A
au cycle 870805364. Les 340 derniers passages communs par trame concordent de 4295 à 4298
(`build-nolto/deepeel desync events output/m3req/ref4298.dsy --compare-bios-last-cycles output/m3req/hle4298.dsy`).

LSPC corrigé à froid dans m0boy `91e2c8cb`. VMODE $4000, 280 mises à jour à l’entrée
cartouche, anim_timer 45 puis 43 à 282. À chaud inchangé, non vérifié.

SRAM euro à froid (`2b336602`), premier échantillon de $320001 remis dans l’historique avant l’entrée
cartouche (cycle 56753008 à $C12768, 3266 cycles avant $122). Les autres profils restent à mesurer.

ZRAM et registres Z80 synchronisés avec SM1 (m0boy `4153277f`, euro à froid). Sans SM1, démarrage simplifié inchangé.
RTC série euro à froid corrigée (m0boy `3578f119`). Commande 01 maintenue après lecture de la date.
Attentes HLE (`fe87c4bc`) : `--wait-only --shared-rng` valide 17 domaines de 282 à 749. Compteur euro à froid corrigé (`284bd8f3`, 6 750 136 instructions).
Remplissage vidéo (`6be8bc69`) et D7 du logo (`e1a1beda`) corrigés. Registres identiques de 282 à 4298.
Commande sonore du logo à 4303 corrigée (`9026627e`, $C1802E). Prochaine action M3 — prolonger les deux captures neutres à 6000 puis comparer sans filtre (`deepeel desync`).

## M6, garde active

`ctest --test-dir build-nolto -R '^neogeo_bios_bytes$'` compare l’image de `synth_rom()` au BIOS euro
(CRC32 9036d879, mots permutés) de `${M0BOY_DIR}/roms/neogeo/neogeo.zip`. Archive absente, saut 77.
`tests/test_neogeo_bios_bytes.c` émet l’image en mémoire. `tests/neogeo_bios_bytes.py` recherche toute
suite de 16 octets, même déplacée, hors remplissage nul et données générées vérifiées par CRC.
Toute modification de ces données réactive la comparaison. Ne plus ajouter de bloc recopié.

**Vérifier** : lancer avant et après la modification, et comparer les deux sorties (elles doivent être identiques) :
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6`
(quinze domaines de 282 à 800, code attendu 0). Puis, après un `ninja -C build-nolto` complet (un `m0recomp` non relié
fait échouer `m68k_flow`), `ctest --test-dir build-nolto -R 'neogeo|^ng_|m68k_flow'`.

Fait le 29 décembre : purge des manettes `$C18462`, attentes `$C1870C` et `$C184EC`, table aléatoire `$C04200`
(table maison, celle du BIOS quand une image est chargée), bloc vidéo (`$C13A3C`, FIX_CLEAR `$C1835E`, LSP_1ST
`$C1839A`, boucle `$C18392`, appels du logo `$C17F62`), bloc son (`$C11F94`, `$C11FB2`, lecture du bus par
`ng_bios_hle_peek`), en-tête de cartouche (`$C121D6`, `$C122D8`, `$C12322`, `hle_bus_read`/`hle_bus_write`),
lancement 1/2 (`$C112D2`, `dispatch_call` et sa table de sept entrées, `$C11396`),
lancement 2/2 (m0boy `f1a750b1`, `bios_launch_return`, test `neogeo_launch`). Le chemin hors scénario
vers `$C11612` est testé jusqu’à l’appel seulement.
Menu et transfert au jeu (m0boy `b97cfc94`, $C111EA et $C11286) convertis en C, 230 octets retirés. Crédits (m0boy `77fffc42`) : 166 octets retirés, appels et retours de SYSTEM_IO vérifiés dans `neogeo_credits`.
Blocs masqués des crédits (m0boy `b7915268`) retirés. Les six tableaux totalisaient 274 octets.
Les sorties des dix domaines restent identiques sur les 519 trames de Top Hunter.

## Règles techniques

- Le mode fidèle reste sélectionnable et sert d’oracle. Aucun comportement propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).
