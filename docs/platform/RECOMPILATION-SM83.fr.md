# SM83 — recompilation GB et GBC, contexte permanent et plan de reprise

**Prochaine action — HLE (2 janvier 2027)** : films TAS CGB sans fichier (H2), essai mesuré et non retenu ([HLE.fr.md](gbc/HLE.fr.md)) : la coupure de trame du film doit d’abord pouvoir tomber dans le boot simulé. H1 relu le 2/01 (voir son état) ; S1 à S5 sont faits (journaux en fin de document).

Audit du 28 décembre 2026 sur deepeel `514f5c3c` et `../m0boy` `6af54083`. Arbres locaux avec modifications, notamment le noyau et les tests de deepeel. Les révisions identifient les sources consultées. Les binaires locaux ont été utilisés sans reconstruction.

## Périmètre et points d’entrée

Suivre les deux modèles communs, [machine fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) et [portage natif](../RECOMPILATION-PORTAGE.fr.md). Garder le fidèle disponible comme oracle et la fenêtre PC commune de m0boy. La priorité générale reste Saturn, puis GBA et GP32. Le [chantier Z80](RECOMPILATION-Z80.fr.md) partage certains encodages avec le SM83. Conserver la sémantique propre au SM83, notamment les drapeaux et les interruptions.

| Couche | Sources à relire | Contrat observé |
|---|---|---|
| Découverte dans deepeel | `src/cpu/sm83/`, `src/mach/gb_machine.c`, `src/explore/core.c`, [couverture GB](gbc/COUVERTURE.fr.md) | Distinguer exécution, voies forcées, données et code copié. Indexer la ROM par `dp_rom_index`. Préserver le PC invité et la banque. |
| Échange | [couverture v1](../m0boy-consommation.fr.md), `tests/cov_loop.py` | Fournir les fichiers par `--coverage`, recueillir les instructions interprétées et régénérer avec les deux couvertures. |
| Génération dans m0boy | `recompiler/src/main.cpp`, `recompiler/src/codegen/meta_emitter.cpp` | La cible GB par défaut est `pc`. Le moteur meta émet les régions C, les entrées de dispatch, les variantes RAM et la configuration. |
| Exécution dans m0boy | `targets/meta/runtime/{gbl.h,gbl_core.c,gbl_gen.h}` | Le bus, les périphériques et le repli interprété restent communs. Lire aussi `docs/platform/gb/RECOMPILATION.fr.md` dans m0boy. |

### Modes à comparer

- **Interpréteur** — lancer l’exécutable généré avec `--interp`. Il contrôle la traduction mais partage les périphériques avec elle. Pour qualifier la machine elle-même, ajouter une référence indépendante.
- **Fidèle** — génération par défaut, registres dans `gbr`, cycles `CY`, synchronisation `SYNC`, repli sur code inconnu. Ajouter `--meta-precise` pour contrôler les frontières temporelles plus finement.
- **Portage** — `--gb-port` (alias `--gameboy-port`, option commune `--port`), `GBL_PORT=1`. Cache local `G` vidé et rechargé aux frontières, appels C directs quand la cible est connue, contrôle du retour invité, accès constants spécialisés. Les attentes reconnues avancent jusqu’à `next_evt` ou terminent une temporisation. Examiner `gb_waits.txt` et le C émis. Une boucle de calcul sans attente reconnue mérite un test de progression des IRQ.
- **Couleur** — utiliser `--target pc --cgb` avec l’octet `$143` à `$80` ou `$C0`, puis contrôler `GBL_CGB=1` dans `src/gbl_config.h`. Le générateur refuse une cartouche exclusivement couleur sans activation CGB. Conserver le cas hybride en mode DMG comme témoin.

Le [bilan GB du 26 décembre](gbc/RECOMPILATION.fr.md) reste utile pour les mesures historiques. F1 est dépassé sur le choix par défaut. Pour G1, le pragma `Os` dépend encore de `GBL_GEN_OPTIMIZE_SIZE` dans l’émetteur. Vérifier la valeur prétraitée du projet PC avant de mesurer. Pour G2, le cache local existe en portage, les accès dynamiques passent encore par le bus. Ne pas extrapoler les gains du fidèle au portage.

## Vérifications du 28 décembre

Depuis la racine de deepeel, avec `M0BOY_DIR` configuré sur `../m0boy` dans le cache CMake local, les commandes suivantes ont réussi.

```sh
ctest --test-dir build -R '^(core_gb_entry|gb_.*|dpisa|dpmachine|cov_loop_gbc?)$' --output-on-failure
for t in test_sm83_reader test_cpu_decoders test_register_ir test_meta_ppu_reference
do
    "../m0boy/build-nolto/bin/$t" || exit 1
done
python3 -B ../m0boy/tests/test_gb_port.py "$PWD/build/bin/m0recomp" "$(mktemp -d)"
```

| Résultat | Portée et limites |
|---|---|
| deepeel 12/12 en 40,52 s | Entrée, boot, ISA, machine, banques et DMA, tables, provenance et deux boucles de couverture. Les deux boucles utilisent `meta` précis sur quatre trames. `gbc_fixture` modifie seulement `$143` et la somme de contrôle. Aucun exercice spécifique du matériel couleur. |
| m0boy 4/4 en exécution directe | Lecteur, encodages, IR de registres (20 000 séquences aléatoires et cas limites), PPU (300 images aléatoires contre référence par pixel). |
| `test_gb_port.py` → `gb port ok` | Cartouche DMG synthétique, couverture écrite par le test. Sur dix trames, image 9, WAV, WRAM et `run_hash` identiques entre fidèle et portage. L’interpréteur est comparé par `run_hash`. Le test vérifie aussi le C et les attentes. |
| Génération PC couleur réussie | Même programme `gb_port_fixture.fixture(wait='poll')`, `$143=$C0`, somme recalculée, même couverture synthétique. Avec `--target pc --cgb --gb-port`, les deux macros valent 1, sept entrées et deux attentes par scrutation. Projet généré uniquement, exécution couleur à vérifier. |

Aucun film ni jeu commercial employé. Ces essais ne mesurent ni le matériel ni les performances du portage.

## Plan de reprise

### S1 — Lectures couleur et preuve de bout en bout

Dans `Generator::const_read`, une lecture constante de `$FF4F` ou `$FF70` en portage peut atteindre `gbl_gen_port_rd_const`. Ce dernier renvoie `$FF` pour `$4C…$7F`, alors que `gbl_core.c` utilise `gbl_vbk` et `gbl_svbk` en CGB. C’est un risque identifié par lecture du code. Vérifier le chemin réellement émis et exécuté avant de conclure.

1. Ajouter une fixture générée dans le build via `tests/build_fixtures.py` et `tests/fixtures/gb.py`. Écrire VBK=0 et SVBK=2, lire chaque registre par `LDH A,(a8)` puis `LDH A,(C)`, déposer les quatre réponses en WRAM fixe. Le bus de référence actuel prévoit `FE FE FA FA`. Changer ensuite les banques et répéter.
2. Partir de la couverture produite par deepeel comme dans `tests/cov_loop.py`. Générer les projets PC couleur fidèle précis et portage avec la même couverture. Exécuter aussi `--interp`. Contrôler les macros, les instructions traduites et l’absence de repli sur les lectures testées.
3. Exiger la même signature dans les trois modes et les deux formes d’adressage. En cas d’écart, suivre le protocole ci-dessous. Si le raccourci est en cause, déléguer les registres concernés au bus CGB et conserver le test DMG et le test couleur.

### Étapes suivantes

| Étape | Travail | Critère de sortie |
|---|---|---|
| S2 — Banques et code mutable | Deux banques MBC au même PC, appel puis changement de banque, saut indirect, deux versions de code en WRAM et routine HRAM. Vérifier aussi les données VRAM/WRAM sélectionnées par VBK/SVBK. | Signature distincte par banque et version, aucun ancien bloc exécuté après modification. Une version inconnue déclenche un repli enregistré puis disparaît des manques après réinjection. |
| S3 — Temps et interruptions | Isoler EI différé, HALT, RETI, timer, attente LY/STAT, boucle de calcul longue, STOP et double vitesse. Ajouter DMA OAM puis HDMA, écran éteint et accès pendant transfert. | Comparer l’ordre des événements, les interruptions servies, les octets transférés et la ligne affectée. Toute attente progresse. Conserver un chemin fidèle pour les séquences dont la synchronisation native reste insuffisante. |
| S4 — Campagne reproductible | Croiser DMG, hybride dans les deux modes et CGB seule. Inclure entrées, sauvegarde batterie, reprise d’état, vidéo et audio via la pile commune. | Publier par scénario durée, couverture, replis, première divergence ou intervalle identique. Vérifier la reprise contre une exécution continue du même mode. |
| S5 — Coût PC | Refaire G1/G2 à compilateur et couverture fixes. Isoler code traduit, bus, conversion d’image et empreintes. Comparer avec et sans PGO, à travail invité égal. | Publier taille, instructions hôte et temps par trame sur plusieurs passages, avec résultats fonctionnels inchangés. Mesurer séparément toute incidence sur les firmwares. |

## HLE intégral — exigence du propriétaire

**Aucun fichier micrologiciel n'est nécessaire, nulle part** : ni dans deepeel (exploration, rejeu, `play`), ni dans
les projets générés (fidèle, portage, `--interp`), ni dans les firmwares META, Pokitto et ESPboy. Tout ce que font
les micrologiciels de la console est du code natif, sans état figé. Le détail des relevés reste dans
[HLE.fr.md](gbc/HLE.fr.md).

### État constaté (m0boy `b54d0a91`, lecture de code)

- `targets/meta/runtime/gbl_boot_hle.c` exécute **DMG Rev 1, AGB, DMG et CGB sans animation**. `HLE.fr.md` les donne
  identiques au vrai boot (14/12, non revérifié ici).
- `DMG0`, `CGB0`, `CGB1` avec animation et les variantes SameBoy retombent sur « non exécuté » (`default`).
  `MGB` aussi dans le `switch`, à confirmer face à l'identité annoncée avec DMG1.
- **Le HLE n'est branché sur aucun programme.** Dans m0boy, personne n'appelle `gbl_boot_hle` ; `gbl_reset` pose
  des registres post-boot constants. Dans deepeel, seul le pont de `desync gb-boot` l'appelle.
- Aucune fonction Super Game Boy : ni commandes, ni palettes, ni bordure, ni multijoueur.

### État de H1 (28 décembre, à relire)

Branché pour les cartouches DMG, dans m0boy et deepeel ; mesures et vérifications au
[journal GB/GBC](gbc/JOURNAL.fr.md). **Critère non atteint en entier** : les cartouches CGB démarrent encore sur les
registres de passation (le programme CGB1 avec animation relève de H2), les films CGB de Gambatte exigent toujours le
fichier du boot ROM (`dp_tas_find_cgb_bios` conservé), et les films, DMG compris, partent de l'état de l'enregistreur
(`gbl_skip_boot`). Les films DMG Gambatte avec `GB_Firmware` ne sont pas démarrés par le HLE. L'animation n'est pas
affichée.

**Relecture du 2 janvier 2027** (m0boy `07399b33`) : le paragraphe ci-dessus est en partie périmé. `gbl_reset` passe
désormais par `gbl_boot_reset`, qui exécute le programme de boot réécrit, DMG comme CGB (sans image ; test
`meta_boot_variants` passé), et l'exploration deepeel démarre par ce chemin (`dp_mach_reset`). Restent les films : ils
partent de `skip_boot` ou du fichier du boot ROM CGB (`dp_tas_find_cgb_bios` conservé). Ce reste dépend de H2.

### Étapes

| Étape | Travail | Critère de sortie |
|---|---|---|
| H1 — brancher | `gbl_reset` et le démarrage de deepeel appellent `gbl_boot_hle` ; variante d'après l'en-tête, le film ou une option ; supprimer les registres figés, `dp_tas_find_cgb_bios` et l'échange de pages. Le vrai boot ROM reste une référence facultative de `desync gb-boot`. | Démarrage sans aucun fichier dans tous les modes ; films TAS de référence toujours synchrones ; coût flash et RAM mesuré sur les firmwares, versions incrémentées. |
| H2 — CGB complet | Passation CGB1 faite (28/12, voir [HLE.fr.md](gbc/HLE.fr.md)). Animation et touches pendant le boot faites le 2/01 (`--boot-animation`). Reste : films TAS CGB sans fichier (essayé le 2/01, non retenu). | `gb-boot` identique sur toutes les cartouches disponibles, état compris. |
| H3 — autres variantes | DMG0, MGB, CGB0. Sans oracle local : écrire d'après la documentation publique et marquer « non vérifié » jusqu'à disposer d'une mesure. Variante inconnue : refus explicite. | Chaque variante de `GblBootVariant` rend un résultat ou une raison écrite. SameBoy : ce sont des programmes libres, pas un matériel ; les retirer ou les justifier. |
| H4 — Super Game Boy | HLE du côté SNES : réception des paquets par `$FF00`, palettes et attributs (`PAL_*`, `ATTR_*`), `CHR_TRN`, `PCT_TRN` (bordure), `MASK_EN`, `MLT_REQ`, registres de passation SGB et SGB2. | Fixtures synthétiques par commande ; affichage identique dans le logiciel et Vulkan à l'échelle 1 ; manettes 2 à 4 par la pile commune. |
| H5 — limites déclarées | `SOU_TRN`, `SOUND`, `DATA_SND`, `DATA_TRN`, `JUMP` demandent le son ou le code de la SNES. | Recenser les jeux qui les emploient ; implémenter avec le cœur SNES de m0boy ou justifier par écrit. |

**Tables de palettes — décidé et fait le 28 décembre 2026.** Le boot CGB colore les jeux DMG avec des palettes
choisies par Nintendo, qu'aucun calcul ne retrouve : ces données (couleurs, sommes de titres, combinaisons de touches)
sont admises dans le dépôt, et elles seules ; aucun code du boot ROM n'est repris. La règle Saturn « aucun octet du
BIOS copié » ne s'applique pas à ces tables. La transcription de SameBoy est retirée : les tables sont **notre relevé**,
produit par `m0boy/targets/meta/tools/cgb_boot_palettes.c` qui exécute le vrai boot ROM CGB sur des cartouches
synthétiques.

- Sortie unique : `targets/meta/runtime/gbl_cgb_palettes.h` (33 palettes, 51 combinaisons, 26 exceptions de 4e
  lettre, 12 combinaisons de touches), lue par le générateur ; le HLE CGB (H2) lira la même.
- Balayage : les 65 536 couples (somme, 4e lettre), l'ancien et le nouveau code d'éditeur, sans éditeur, les 256
  ensembles de touches. Rejouer : `cgb_boot_palettes BOOT.gbc --sweep sortie.h [cache]`.
- Test `cgb_boot_palettes` : 539 boots complets concordent avec la table ; « skip » sans le boot ROM
  (`-DM0BOY_CGB_BOOT=` pour le désigner).
- Écarts avec l'ancienne transcription : la palette BG était fausse pour les sommes `$36`, `$49`, `$5C`, `$CE`,
  `$D1`, `$F0` et pour `$27`, `$46`, `$B3`, `$BF` avec leur 4e lettre discriminante (`B`, `E`, `B`, `C`). Les douze
  combinaisons de touches sont identiques. Seules les touches d'une direction, seule ou avec A ou avec B, agissent :
  l'ancien code de la plateforme lisait hors de sa table avec A et B ensemble.
- Pas de mode CGB dans les firmwares META et Pokitto (décision du 28/12, RAM insuffisante). Un titre DMG que la
  console ne reconnaît pas y reçoit, comme un titre reconnu, l'entrée « GBC » du menu avec la palette par défaut de
  la Color (vert et bleu). La palette de démarrage reste « Vert » pour tous les titres ; le gris reste au menu et
  dans les combinaisons de touches. La note antérieure « les firmwares le laissent en gris » était inexacte : ils démarraient
  en « Vert » et n'avaient pas d'entrée « GBC » pour ces titres.
- Le dessin « GAME BOY » du boot ROM CGB n'est pas une palette : afficher l'animation demande soit un dessin à
  nous, soit une décision sur cette donnée.

## Manques relevés à la relecture (28 décembre 2026)

| Manque | Constat | À faire |
|---|---|---|
| Cartouches | MMM01, MBC6, MBC7, caméra, TAMA5, HuC1 et HuC3 sont listés avec un contrôleur `-1` (`system/gameboy/rom.cpp`). Le plan n'en parle pas, ni de MBC1M, MBC30, RTC, vibreur, liaison série et infrarouge. | Vérifier le refus explicite, puis un contrôleur par commit avec fixture ; justifier ceux qui restent dehors. **30 décembre** : refus explicite confirmé (`meta_emitter`) ; HuC1 écrit d’après Pan Docs (`GBL_MBC 6`, CTest `meta_hardware_rules_huc1`), non essayé sur un jeu ; banque ROM 0 prise telle quelle, faute de précision dans la documentation. MBC30 : les huit bits de banque au-delà de 2 Mio (non essayé). Restent dehors MMM01, MBC6, MBC7, caméra, TAMA5 et HuC3. |
| Conformité matérielle | Le tableau `GB_CONFORMANCE.fr.md` date du 4 novembre, d'un cœur DMG sans boot : 430 passes, 291 échecs, 227 sans verdict sur 948. | **Relancé le 31 décembre** (31 ROM gagnées, aucune perdue ; table de cycles fausse depuis le 14/12 corrigée) ; CTest à corpus externe, « skip » sans lui ; comparer à l'écran les suites sans protocole (dmg-acid2, mealybug, gambatte). |
| Différentiel du code généré | `meta_random` (30 décembre) : programmes aléatoires MBC1, DMG et CGB, vitesse double comprise (appels entre banques, retour empilé à la main, `RET` conditionnels, `JP HL`, code copié en HRAM et en WRAM (automodifié), DMA OAM, `SVBK`, `VBK`, GDMA, `HALT`, IRQ du timer, VBlank et STAT), constructions issues de la couverture entière puis amincie ; WRAM, image et état égaux à `--interp` sur huit graines. **Défaut trouvé et corrigé** : en CGB, le code traduit écrivait et lisait toute adresse constante `$D000–$DFFF` (et son écho) dans la banque 1, quel que soit `SVBK` ; un `EI` placé à la fin du code traduit laissait l’interruption passer avant l’instruction suivante (trouvé à couverture amincie). | Banc commun avec le [plan Z80](RECOMPILATION-Z80.fr.md). En CGB, les conflits de bus pendant le DMA OAM ne sont reproduits que par l'interpréteur : le test coupe les interruptions autour du DMA, comme les jeux. |
| Coût | `tests/bench_reference.json` donne 12,91 instructions hôte par instruction invitée en GB et GBC, pour le fidèle sur cible `meta`. Portage et cible `pc` non mesurés. | Étendre `bench_platforms.py` : portage, `pc`, séparément CPU, PPU et APU. |
| Conventions communes | Le plan ne les reprend pas. | Par cible : lecture v1 ; export des replis v1 ; empreintes égales à l'interpréteur ; un traducteur par processeur ; coût consigné ; aucune analyse statique dans `m0recomp`. Chaque case renvoie à un test ou à une justification. |

Ordre conseillé : H1 (il change l'état de départ de toutes les mesures), S1, S2, S3, H2, le différentiel, S4, S5,
H3, H4, H5.

## Consignes à l'exécutant

- Une étape à la fois, puis relecture. Arbre de travail isolé, sans publication ; signer avec l'identité réelle de
  l'intervenant.
- Aucun boot ROM, ROM, corpus externe ni sortie de jeu dans les dépôts. Aucun code d'un autre émulateur.
- Compiler avec `-j1`, tests avec `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`. Ne jamais modifier une référence
  pour masquer un écart. Annoncer ce qui n'a pas été essayé.

## Protocole permanent

- Pour toute divergence, employer `deepeel desync` contre une référence. Vérifier d’abord la disponibilité des captures pour les exécutables générés et les domaines nécessaires. Si un diagnostic manuel reste nécessaire, étendre desync de façon générique, réessayer la capture et commiter cette extension. Aucun traitement propre à une ROM.
- Comparer aux mêmes événements observables les entrées, l’image, le son, la mémoire utile et la sauvegarde. Documenter séparément PC, cycles, pile inactive et empreinte d’état brute. Une différence de ces derniers en portage demande une qualification. Ne jamais masquer un décalage visible en déplaçant arbitrairement la trame de départ.
- Garder les ROMs réelles hors dépôt, les sorties locales dans `output/`. Pour tout TAS, résoudre les métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py` et arrêter si la résolution échoue.
- À chaque reprise, relever les deux révisions, les modifications locales, la provenance des binaires, les options, la fixture et les résultats. Consigner les mesures dans le [journal GB/GBC](gbc/JOURNAL.fr.md), puis actualiser ici l’état, les risques et la prochaine action vérifiable.

## Journal S1 — 29 décembre 2026

Risque confirmé puis corrigé : en portage CGB, la lecture à adresse constante de `$FF4D` (KEY1), `$FF4F` (VBK),
`$FF55` (HDMA), `$FF68`–`$FF6B` (palettes) et `$FF70` (SVBK) rendait `$FF`. `gbl_gen_port_rd_const` délègue
maintenant ces registres au bus. CTest `gb_cgb_ports` (couverture de deepeel ; projets précis et portage, avec et sans
`--interp`, lecture par `LDH A,(a8)` et `LDH A,(C)`) : avant correction le portage différait, après les quatre
exécutions ont la même empreinte de WRAM. Cartouche synthétique seulement ; des jeux GBC portés ont pu être touchés.

## Journal S2 — 29 décembre 2026

CTest `gb_banks_ramcode` (cartouche synthétique MBC1) : même PC dans trois banques, `JP HL`, routines réécrites en
WRAM et HRAM. Les quatre exécutions (précis, portage, avec et sans `--interp`) donnent la même WRAM. Trois défauts
trouvés et corrigés :

- recompilateur : la couverture de deepeel ne marque pas les points d’entrée ; dans une banque commutée, le début de
  chaque suite couverte est maintenant une entrée (58 → 26 instructions interprétées) ;
- deepeel : la clé de l’archive `--rtcode` mélangeait `pc` et premier octet par un ou exclusif, `($C102, $12)` et
  `($C103, $13)` se confondaient et une instruction disparaissait (toutes plateformes écrivant cette archive) ;
- recompilateur : la suite commune de plusieurs versions d’une routine n’était rattachée qu’à la dernière.

Après réinjection des replis et de l’archive : 0 instruction interprétée. Les banques VRAM/WRAM (VBK, SVBK) restent
couvertes par `cov_loop` gbc et `gb_cgb_ports`.

## Journal S3 (partiel) — 29 décembre 2026

CTest `gb_timing` (cartouches synthétiques DMG et CGB) : EI différé, HALT, RETI, timer, attentes LY/STAT, boucle
longue, DMA OAM, écran éteint ; en CGB, `STOP` (double vitesse) et HDMA par ligne. Chaque événement consigne son
étiquette et `LY` en WRAM. Défauts trouvés et corrigés (m0boy) :

- le recompilateur traduisait `STOP` en `NOP` : un jeu CGB recompilé ne passait jamais en double vitesse (141
  événements contre 273 à la trame 2) ;
- portage : une boucle qui lit un registre matériel sans être reconnue comme attente bloquait (ici la fin du HDMA,
  `$FF55`) ; son retour compte maintenant la durée du tour et sert les événements.

État : projet précis égal à l’interpréteur à 2, 3, 10 et 60 trames, en DMG et en CGB ; `--interp` du portage aussi.
Le portage diffère dès la trame 2 (ordre d’une interruption et de l’instruction voisine, attendu) et progresse au même
rythme.

Écart de la trame 17 (CGB) expliqué : **défaut du PPU, présent dans l’interpréteur** ; une ligne ayant passé sa HBlank
programmait la prochaine échéance sans tenir compte d’un HDMA en cours, et le bloc suivant partait quand une autre
échéance rattrapait le PPU (348 cycles ici). Le résultat dépendait de la fréquence des synchronisations. Corrigé.
`desync syncpoints` le désigne seul : l’hôte construit avec `-DGBL_TRACE` écrit `sp` par instruction et `st` à chaque
interruption et bloc HDMA ; sur l’ancien PPU : « slice stop 111, 15231380 001bc contre 15231728 001b9 ».

    host --frames 18 --trace 16 400000 > cand.txt ; host … --interp > ref.txt
    desync syncpoints ref.txt cand.txt

Limite relevée : un DMA OAM sur CGB interruptions actives perd l’empilement en WRAM chez
l’interpréteur, pas dans le code traduit ; la cartouche l’évite avec `DI`, comme les jeux.

## Journal S4 — 29 décembre 2026

CTest `gb_campaign` (cartouche synthétique MBC1 avec RAM sur pile : compteur de démarrages, manette lue à chaque
VBlank, fond et note), entrées fixes, 90 trames, couverture deepeel. Quatre profils : DMG, hybride sans et avec
`--cgb`, CGB seule ; projets précis et portage, avec et sans `--interp`. Résultat : image, WRAM, son (WAV) et
sauvegarde identiques partout ; sauvegarde relue au démarrage suivant ; `--state-test 30 30` identique à l’exécution
continue. Durée courte et cartouche synthétique : ce n’est pas une preuve sur des jeux.

## Journal S5 — 29 décembre 2026

Fixture DMG `gb_port_fixture` (attente par scrutation), couverture fixe, projets PC, 3 000 trames, gcc `Release` ;
temps CPU = médiane de 5 passages sur une machine partagée (indicatif). Instructions hôte x86-64 par trame ;
même empreinte WRAM dans les six constructions.

| Construction | Tout | Sans empreinte d’image | Sans rendu ni empreinte | Temps total | Code (octets) |
|---|---:|---:|---:|---:|---:|
| Précis | 527 420 | 420 183 | 256 088 | 226 ms | 124 491 |
| Précis, `GBL_GEN_OPTIMIZE_SIZE=0` | 531 623 | 424 386 | 260 291 | 218 ms | 134 087 |
| Précis, PGO | 429 172 | 321 926 | 193 320 | 209 ms | 116 347 |
| Portage | 326 387 | 219 150 | 55 054 | 172 ms | 120 339 |
| Portage, taille désactivée | 325 526 | 218 289 | 54 193 | 171 ms | 123 695 |
| Portage, PGO | 281 442 | 174 196 | 45 589 | 160 ms | 111 791 |

Coûts fixes par trame : empreinte d’image 107 k, conversion et rendu environ 164 k. Hors eux, le portage exécute 4,7
fois moins d’instructions que le précis. PGO : −14 à −25 %. G1 (`Os` sur le code généré) : sans effet utile sur ce
programme, le code généré est petit ; réglage conservé. Fixture synthétique seulement. Aucun changement de firmware.

## H3, premier lot — 30 décembre 2026

`MGB` est pris par le HLE : programme DMG, `A = $FF` à la passation (documentation publique, **non vérifié** faute de
mesure). Chaque variante de `GblBootVariant` s’exécute ou donne sa raison (`gbl_boot_hle_reason`) : `DMG0` et `CGB0`
ne sont pas écrits faute d’image ou de mesure ; les programmes SameBoy sont des logiciels libres, pas un matériel.
CTest `meta_boot_variants` (m0boy). `desync gb-boot` affiche la raison. Restent : `DMG0` et `CGB0`.


## H3, second lot — 30 décembre 2026

`DMG0` (programme DMG, registres de passation propres, durée du DMG) et `CGB0` (programme CGB1, wave RAM laissée
comme à la mise sous tension) sont écrits d’après la documentation publique : **non vérifiés**, aucune image ni mesure
ici. Test ciblé `meta_boot_variants` passé. Restent H1 à relire, H2, H4, H5.

## H4, premier lot — 30 décembre 2026

`gbl_sgb.{c,h}` (m0boy) reçoit les paquets écrits sur `$FF00` et applique `PAL01/23/03/12`, `MASK_EN` et `MLT_REQ`
(documentation publique, non mesuré ; test `meta_sgb_packets`). Les autres commandes sont comptées dans `ignored`.
**Pas encore branché** sur `gbl_core`. Restent : branchement, réponse de `MLT_REQ` à la lecture, `ATTR_*`,
`CHR_TRN`, `PCT_TRN`, affichage et registres de passation SGB/SGB2.

## H4, second lot — 30 décembre 2026

`ATTR_BLK`, `ATTR_LIN`, `ATTR_DIV`, `ATTR_CHR` remplissent la carte 20×18 ; les manettes de `MLT_REQ` tournent sur le front montant de P15. Test ciblé `meta_sgb_packets` passé. Restent le branchement sur le cœur, les registres de passation, `ATTR_SET`, les transferts (`PAL_TRN`, `ATTR_TRN`, `CHR_TRN`, `PCT_TRN`) et l’affichage.

**Branchement sur le cœur (30 décembre 2026).** Sous `GBL_SGB` (désactivé par défaut tant que le côté SNES n'est pas affiché), une cartouche qui se déclare SGB voit ses commandes P1 reçues et `MLT_REQ` répondu à la lecture (numéro de manette avec les deux lignes hautes, boutons sur la manette 1 seule). L'état est sauvegardé. Test `meta_sgb_core`, cartouche synthétique ; aucun jeu réel essayé. `PAL_TRN`, `ATTR_TRN`, `PAL_SET` et `ATTR_SET` sont écrits (le transfert lit les tuiles affichées à la fin de la commande, pas sur les trames suivantes comme la SNES). Les registres de passation (SGB, et SGB2 avec `GBL_SGB=2` ; le boot exécuté reste celui de la DMG), `CHR_TRN`, `PCT_TRN` et la composition 256×224 de la bordure (`gbl_sgb_border`) sont écrits. Restent : l’affichage par la pile commune (palettes, masque, bordure ; logiciel et Vulkan) et les manettes 2 à 4.

## H4, affichage PC — 30 décembre 2026

`gbl_sgb_compose` rend l’image 256×224 (palettes par tuile, `MASK_EN`, bordure) ; l’hôte `_play` la montre par la
fenêtre commune quand il est construit avec `-DGBL_SGB=ON` (désactivé par défaut : un film DMG reste synchrone).
Tests `meta_sgb_packets` et `meta_sgb_core` passés ; projet généré d’une cartouche synthétique construit avec l’option et lancé sans écran ; aucun jeu réel essayé.
Les manettes 2 à 4 passent par `pc_frontend_players` (un enregistrement de bande par trame pour les quatre ; le fichier
texte `--record-input` ne garde que la première) ; `meta_sgb_core` vérifie la manette 2, aucune manette réelle essayée.
Reste : affichage sur console. Il est hors de la cible actuelle (PC) : non écrit. La bordure (256×224) dépasse les
écrans de la Pokitto (220×176) et de la META (160×128) ; les palettes et attributs sur 160×144 resteraient possibles.

## H5 : commandes hors de portée — 30 décembre 2026

`SOU_TRN`, `SOUND` et `DATA_SND` s’adressent au processeur sonore de la SNES et au pilote du programme Super Game Boy,
un micrologiciel Nintendo qu’aucun programme ne doit embarquer ; `DATA_TRN` et `JUMP` chargent puis exécutent du code
65C816 qui appelle ce même micrologiciel. Le cœur SNES de m0boy saurait exécuter le processeur, pas remplacer ce
programme sans le réécrire. Ces commandes restent ignorées : l’image et le jeu continuent, le son ou l’effet SNES
manque. L’hôte compte les commandes ignorées et donne leurs numéros en fin de course (`sgb_ignored`), ce qui désigne
les jeux concernés sans inventaire préalable ; aucun jeu réel n’a été recensé ici.

**30 décembre 2026 — deux modes.** La cible PC génère le mode précis par défaut, `--port` reste le mode rapide. Les consoles gardent le code budgété tant que le coût flash du précis n’est pas mesuré. Vérifié : `gb_port_end_to_end`.

**30 décembre 2026 — coût flash mesuré sur META** (Super Mario Land, profil local hors dépôt, 5 884 instructions,
arm-gcc 7.2) : 22,4 octets par instruction en budgété, environ 55 en précis (`--meta-precise`). Le précis complet
déborde de 200 ko ; les consoles gardent donc le code budgété par défaut (décision close). L’estimation du générateur
(runtime 40 ko, 20 octets) laissait l’édition de liens déborder de 8,7 ko : elle vaut maintenant 58 ko et 24 octets
(60 en précis), et les deux firmwares se lient (5 034 et 2 013 instructions compilées, 94 % et 93 % de flash).
Non vérifié sur la console.
