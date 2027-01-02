# Recompilation 68000 — contexte permanent

Ce fichier suffit pour reprendre après une remise à zéro. Ne lire que lui et les sources qu’il cite : ni le
[journal](RECOMPILATION-M68K-JOURNAL.fr.md), ni les autres documents, ni l’historique git.

## Économie

- **Git, le strict nécessaire.** Au début, `git pull --rebase` dans memscan (`master`) et m0boy (`main`) si le dépôt est propre.
  **Commit et push uniquement si le code a changé.** Garder les mises à jour documentaires seules en local jusqu’au prochain commit de code.
  Dans chaque dépôt concerné, commiter les changements de l’étape, puis `git pull --rebase` et `git push`.
  Aucun clone, worktree, copie, `/tmp` ni branche. Signer avec `Co-Authored-By` au nom de l’agent.
- **Tests ciblés**, une fois, quand le code est écrit. Sortie longue : la rediriger et n’en lire que les échecs.
- **Pas d’attente.** Rejeu TAS autorisé. Aucun contrôle de plus de cinq minutes.
- **Pause uniquement après modification du code.** Enchaîner les diagnostics sans pause. Mettre à jour ce fichier (moins de 80 lignes), 5 à 10 lignes au
  journal, appliquer la règle Git ci-dessus et rendre compte avant la pause.

## État au 30 décembre 2026
M0 à M6 terminés hors synchronisation des TAS. M3 repris sur Ristar JP. Rejeux M5 reportés.
Coûts à ne pas faire reculer (instructions hôte par instruction invitée) : `bench_md` 29,74
(29,52 avant le test de privilège), `bench_neogeo68k` 21,50. Au 30 décembre (m0boy `e1ec0d54`) : 30,19 et 21,48
(le vecteur 3 les avait portés à 33,04 et 30,45). Au 2 janvier, `bench_md` était remonté à 32,45 : les
crochets `M0_SYNCPOINTS` et `--lockstep` étaient appelés à chaque tranche ; sortis du chemin chaud, 30,51
(Neo Geo 21,48). Reste 0,32 sur MD depuis le 30 décembre, non localisé. `saturn_sound` corrigé (m0boy : une erreur
d'adresse ne facture plus l'attente des mots jamais lus).

## M3
Fait : démarrage Neo Geo HLE de Top Hunter contre le BIOS euro (21 domaines sans écart de 282 à 5500, table
aléatoire commune ; détail au journal). Ne plus prolonger ce contrôle.

Fait (m0boy, `tests/m68k_vectors_test.c`) : interpréteur contre les vecteurs indépendants SingleStepTests
(clone hors dépôt, `-DM68K_VECTORS_DIR=…/v1`), 0 faux sur 261 894 hors erreur d'adresse. Exception de privilège
(vecteur 8) dans l'interpréteur et le C produit ; formes en RAM Saturn en modes superviseur et utilisateur, tranches
longues. Vecteur 3 validé sur les 55 606 cas du corpus, voir `../m0boy/docs/M68K.fr.md`.

Fait : Sonic 1 (REV00), natif contre `--interp` par `deepeel desync`, fidèle et portage : attract sur 3000 trames et
entrées du film 5121M (résolu par `tasdb emu`, BizHawk 2.8) sur 6000 trames, aucun écart, aucun repli. La
synchronisation du film avec BizHawk n'est pas vérifiée.

Fait (m0boy `3ea3515b`) : entrée des IRQ autovectorisées déjà acceptées, niveaux 1 à 7 dans les deux modes,
trame de pile, SR, PC, 44 cycles et RTE selon le [manuel Motorola](https://www.nxp.com/docs/en/reference-manual/MC68000UM.pdf).
Le test ne couvre ni l’arbitrage ni la chronologie du bus.

Fait (m0boy `3260f30e`) : ordre des trames synchrones corrigé (PC bas, SR, PC haut), 21 352 écarts éliminés.
Fait (m0boy `fa9d2d63`, `31febf10`) : MOVE.L et MOVEM.L vers -(An), 147 et 157 écarts éliminés, formes MD et Neo Geo validées.
Fait : unaires, ADD, SUB, AND, OR, EOR, EORI, ADDX et SUBX longs en mémoire. Avec `5f97f37f`, les 30 850 écarts
d’ordre sont éliminés et toute régression hors vecteur 3 fait échouer `m68k_vectors_test`.
Fait : BRA/Bcc, BSR, DBcc, JMP, JSR, RTS, RTR et RTE (`43180179`). Les 8 026 lectures d’instruction fautives concordent.
Vecteur 3 terminé sur SingleStepTests (m0boy `16d81b3a`), 317 500/317 500 conformes, ordre compris. Formes MD et Neo Geo validées sur 362 040 exécutions chacune.
M3 BizHawk 2.9.1, Ristar JP 5863M. Ancienne capture ristar5, D3 en avance à 165. Rejeu ristar6, premier écart WRAM $FDF6 à 158. Coûts vérifiés de $0C97C8 à la boucle $46CC incluse.
GPGX 3420 (m0boy `73959cca`) reporte les fractions aux lignes, V-int et trames. Sept trames NTSC validées. HV, VBlank et FIFO H32 testés sur sept phases (`771184da`).
DMA GPGX `cc92922c` validé sur sept phases. CRAM et VSRAM en blanking confirmées (`1fc906d5`). FIFO plein corrigé (`185e4ec0`). Statut FIFO GPGX corrigé (`88199fae`). Transitions FIFO VRAM ↔ CRAM H32 corrigées (`de9040c5`). FIFO pleine en fin de ligne H40 validée (`23ecd9c9`). Profil TAS BizHawk 2.9.1, entrée VBlank validée en CRAM H32 et H40 (`tests/test_md.c`). Bit VBlank forcé à la lecture quand l’affichage est coupé en rejeu GPGX. FIFO préservée affichage coupé. Les essais ristar6 à ristar9 en `--dsy` excluaient le profil TAS. Pour le tester, utiliser `--dsy-free` avec le film. ristar10 : GPGX confirmé à 3420, premier écart WRAM à 165, $FDF3 ($60 contre $C0). ristar11 : WRAM identique sur 1 600 trames avec et sans le correctif FIFO sous GPGX. ristar12 confirme le même résultat pour le filtre de statut, FIFO active. desync --m68k-rom suggère MOVEM.L à $4938, D3 en avance de trois pas de 32 à 165. WRAM identique de 166 à 170. ristar13 : DP_MD_PCLOG=164 confirme six appels, cinq tours complets à 432 cycles conformes. ristar14 : 5 732 accès de $0C97C8 à $46CC conformes avec --wrap 128005. ZRAM 16 bits corrigée pour le rejeu BizHawk (m0boy 1e35e976, tests/test_md.c). Phase ZRAM séparée conservée, phase commune rejetée après écart $FDF7 à 170 (ristar15). ristar17 identique à ristar12 sur 1 600 trames. ristar18 : domaines main_pc et m68k_d (D0–D7, mots de 32 bits petit-boutistes). PC et D0 divergent à 163, seul D0 à 164 ($42 contre $08 en octet bas), D3 confirme +96 à 165. ristar19 : D0 identique de 151 à 160, D1 décalé de 1 à 158–160, D0 en écart de 24, 24, 25 puis 58 à 161–164. ristar20 : --wrap-master 896040 révèle des écarts de phase après la frontière 161, masqués par --wrap entier. De $64EE à $46CC, résidu global −2 horloges sur 13 924 accès ZRAM. ristar20 trame 161 : --vram-h40-late 4970:497e explique les 370 MOVE.L avant $64EE. Ordre GPGX --vram-h40, premier écart après $4970 (153 contre 165 cycles). ristar23 : DP_MD_GPGX_FIFO_LEAD=1 expérimental, rejeu GPGX seul (m0boy 7bf4d92e). Les 374 MOVE.L depuis $4974 concordent, D0 en écart de 16 à 161, $FDF3=$A0 à 165. Désactivé par défaut (1 076 trames WRAM différentes contre 1 074 sur 1 600). Suite : remonter sur DP_MD_PCLOG=159 et comparer la fin de rafale avant le rebouclage de trame, FIFO et D1, dans les deux modes avec desync. Horloge maître interne GPGX non relevée. 9785S dès 1, 5121M autre version.
M2 WRAM MD : profils `# m68k-ram` de deepeel et `md_pc`, variante majoritaire gardée instruction par instruction.
`md_wram_chain` vérifie le repli sur modification puis le retour au natif, en fidèle et portage.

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

- Fidélité matérielle dans m0boy, oracle sélectionnable. Écarts BizHawk exclusivement dans le profil de rejeu TAS de deepeel, hors capture alignée (`fa9c1a61`). Aucun cas propre à une ROM.
- Une divergence causée par ton code se corrige tout de suite, avec `deepeel desync` sur une capture courte.
- Aucune ROM, BIOS ni sortie de jeu dans les dépôts. Essais sans son ni fenêtre
  (`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`).
