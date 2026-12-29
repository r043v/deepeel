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

## Prochaine action : M3, première divergence WRAM à la trame 3054

Top Hunter neutre, euro. Demande 1 ($C11432) faite dans m0boy `1c29444b`, demande 2 ($C1149A)
dans `b551dc36`. À la trame DSY 4296, les 3 919 PC et cycles relatifs jusqu’à $C11142 inclus
concordent. Décalage de +16 cycles déjà présent à $C00444. Image, palette et board identiques de
4295 à 4298, mais main_pc, WRAM et VRAM divergent en amont. Écarts dès 282 sur clocks, lspc, sram, zram et z80_regs.

`build-nolto/deepeel desync output/m3req/{real,hle}-long.dsy --domain wram --show 5`
(1500 à 4296, avant correction du retour à 4295) donne cinq octets dès 3054, premier à $105BE0.
Puis main_pc et VRAM à 3061, image à 3066. Recapturer avec `DEEPEEL_DSY_FROM=3053`,
`--dsy-boot 3054` et `--dsy-events` (cartouche et BIOS comme dans `tests/neogeo_boot_desync.py`).
Comparer avec `deepeel desync events --writes --with-pc --address 0x105be0`, puis `--exec`.
Pour la relance, conserver le témoin `output/m3req/{real,fixed}.dsy` (4295 à 4298).

## M6, garde active

`ctest --test-dir build-nolto -R '^neogeo_bios_bytes$'` compare l’image de `synth_rom()` au BIOS euro
(CRC32 9036d879, mots permutés) de `${M0BOY_DIR}/roms/neogeo/neogeo.zip`. Archive absente, saut 77.
`tests/test_neogeo_bios_bytes.c` émet l’image en mémoire. `tests/neogeo_bios_bytes.py` recherche toute
suite de 16 octets, même déplacée, hors remplissage nul et données générées vérifiées par CRC.
Toute modification de ces données réactive la comparaison. Ne plus ajouter de bloc recopié.

**Vérifier** : lancer avant et après la modification, et comparer les deux sorties (elles doivent être identiques) :
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6`
(dix domaines de 282 à 800, code attendu 0). Puis, après un `ninja -C build-nolto` complet (un `m0recomp` non relié
fait échouer `m68k_flow`), `ctest --test-dir build-nolto -R 'neogeo|^ng_|m68k_flow'`.

Fait le 29 décembre : purge des manettes `$C18462`, attentes `$C1870C` et `$C184EC`, table aléatoire `$C04200`
(table maison, celle du BIOS quand une image est chargée), bloc vidéo (`$C13A3C`, FIX_CLEAR `$C1835E`, LSP_1ST
`$C1839A`, boucle `$C18392`, appels du logo `$C17F62`), bloc son (`$C11F94`, `$C11FB2`, lecture du bus par
`ng_bios_hle_peek`), en-tête de cartouche (`$C121D6`, `$C122D8`, `$C12322`, `hle_bus_read`/`hle_bus_write`),
lancement 1/2 (`$C112D2`, `dispatch_call` et sa table de sept entrées, `$C11396`),
lancement 2/2 (m0boy `f1a750b1`, `bios_launch_return`, test `neogeo_launch`). Le chemin hors scénario
vers `$C11612` est testé jusqu’à l’appel seulement.
Menu et transfert au jeu (m0boy `b97cfc94`, $C111EA et $C11286) convertis en C, 230 octets retirés.
Crédits (m0boy `77fffc42`) : 166 octets retirés, appels et retours de SYSTEM_IO vérifiés dans `neogeo_credits`.
Blocs masqués des crédits (m0boy `b7915268`) retirés. Les six tableaux totalisaient 274 octets.
Les sorties des dix domaines restent identiques sur les 519 trames de Top Hunter.

## Règles techniques

- Le mode fidèle reste sélectionnable et sert d’oracle. Aucun comportement propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).
