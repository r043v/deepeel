# Saturn — audit et plan de reprise

**28 décembre 2026 · R7 terminé ; R8 jeu complet et R9 généralisation non satisfaits (écarts mesurés : 300 trames, 295 050 interprétées, 549 instructions manquantes ; WipEout non commencé).**

Ce fichier pilote les priorités Saturn après chaque pause. Les plans spécialisés gardent les recettes et les historiques. Si deux bilans divergent, vérifier les révisions, le profil et les entrées avant de reprendre un chiffre.

## À lire avant de reprendre (ajouté le 27/12 au soir par Claude)

Les deux branches locales incluent les corrections publiées du 27 décembre. Voir la revalidation en fin de plan.

Ce qui a changé côté Saturn :

- [CONFORMITE](CONFORMITE.fr.md) : chaque écart de [FIDELITE](FIDELITE.fr.md) a un verdict sur code et manuel. Corrigés :
  VDP1 (MON, Gouraud, COPR/LOPR/MODR, EDSR), VDP2 logiciel et shader (ratios, ombres, priorité spéciale, écran de
  ligne, mosaïque, gradation, RBG1, coefficients, HCNT), SCSP, SCU/DMA, CD, SMPC, SH-2 (exceptions, FRT, DIVU,
  HBlank et VBlank de l'esclave). Ne pas refaire ces points.
- **Reste à faire et confirmé** (pas dans les étapes ci-dessous) : cartouche ROM CS0 (KOF 95, Ultraman), changement de
  disque, souris, clavier et multitap, `SYSRES`, facteur DMA Sound Request, Timer 0 et 1, attentes A-bus, durée du Seek,
  rotation et HDTV du VDP1.
- **NiGHTS porté** : le film adapté `n9c0.pads` donne les mêmes scènes aux mêmes trames ; le temps de jeu diffère sur
  les trames 41909, 42959 et 44561 depuis la correction `ISEL`/`IMXL` du DSP son (conforme à ST-077). Avec PGO :
  55,46 G instructions sur la partie témoin, +2,9 % sur le binaire de référence du 27/12 (53,9 G). Détails :
  `m0boy/targets/saturn/PERF.fr.md`.
- **Règle du propriétaire** : un TAS doit toujours se rejouer, natif ou fidèle, sans réadapter le film ; une désynchro
  est un défaut du mode. L'adaptation `n9c0.pads` ne la respecte pas encore : à traiter.
- **Couverture v1 de NiGHTS** : un rejeu complet du film 3810M dans deepeel (`--replay-only`) a été lancé le 27/12 au
  soir. Sa synchronisation n'est pas vérifiée ; le portage natif est encore généré depuis d'anciens relevés convertis.
- Tous les cœurs ont été audités : [audits](../../audits/README.fr.md), et leur [contrôle](../../audits/META-AUDIT.fr.md)
  (les traducteurs statiques, eux, restent à auditer).

## Ressource de travail pour la reprise

Le propriétaire met à disposition un serveur **OpenCode** avec **DeepSeek V4.1 Flash 1214** via **OpenCode Go** pour implémenter des changements ou exécuter des tests. À la reprise, vérifier dans le catalogue du serveur que l’identifiant historique `opencode-go/deepseek-v4.1-flash` correspond bien à la révision 1214. Voir [les précédents OpenCode](PLAN-NATIF.fr.md).

Pour les lots suivants, délimiter les fichiers et le test attendu pour chaque tâche. Isoler les modifications dans un worktree dédié. Relire les changements, reproduire les résultats et consigner la contribution dans le journal et le commit avant la pause.

## Diagnostic

| Axe | Démontré | Ce qui manque pour conclure |
|---|---|---|
| Fidélité | Tests ciblés des CPU, du bus et des périphériques. Plusieurs modèles de timing. | Premier événement divergent localisé sur scénarios reproductibles, puis confrontation aux références indépendantes. |
| Découverte | Exécution instrumentée, fourches, provenance CD, sessions et éclaireurs. | Mesurer ce qui échappe à chaque technique et ce que la reprise perd. Un pourcentage du disque ne mesure pas le code jouable. |
| Recompilation | Régions C SH-2 et chemins natifs spécialisés, avec machine et repli. | Livrer un [vrai portage natif](#vrai-portage-natif) du jeu complet, puis reproduire la génération sur un second titre. |

L’optimum visé est un portage qui conserve les effets observables par le jeu, avec la machine fidèle sélectionnable comme oracle. Aucun taux global de fidélité, de complétude ou de vitesse maximale ne découle des tests actuels. Les chiffres sur jeux sont des observations de l’outil.

## Ce que fait le code

### Fidélité

Le runtime est dans `../m0boy/targets/saturn/runtime/`. L’adaptateur `src/mach/saturn_machine.c` installe les observateurs du bus et des copies. `DEEPEEL_SATURN_INTERP=1` permet d’isoler le chemin interprété. L’accord de deux chemins partageant le même périphérique ne valide pas ce périphérique.

- **Temps et concurrence.** Distinguer les deux SH-2, cache, arbitrage du bus, DMAC, SCU et instant d’acceptation des IRQ. Le profil `none` a reçu des calages Saturnus. Revoir chaque écart avec [la table SH-2](cpu/SH2.md), les documents matériels et les oracles Saturnus, Ymir et Yabause. Garder les adaptations de film identifiables.
- **CD et DMA.** Dans `saturn_devices.c`, un descripteur indirect hors WRAM ou un échec de `dma_burst` peut incrémenter `dma_unsupported`. Dans `dp_saturn_report`, le nombre de commandes CD est un maximum partagé tandis que les commandes non traitées viennent de l’état courant. Un zéro final ne garantit donc pas que tous les chemins ont été servis. Relever le premier cas avec PC, commande, source et destination avant de juger sa légalité.
- **Son.** Le [bilan WipEout](COUVERTURE.fr.md) décrit le correctif m0boy `92261068`. Le commit `404b1078` a ensuite retiré le traitement spécial de la faute dans `saturn_m68k.c:run_core`. Les encodages illégaux passent désormais par les exceptions du cœur commun. La progression de `saturn_snd_tick` dépend des cycles rendus. La campagne historique ne prouve pas le comportement de cette nouvelle version.
- **BIOS et vidéo.** Séparer [services HLE](HLE.md) et BIOS réel, lecture CPU des mémoires vidéo et présentation finale. Comparer les retours des services, statuts, VRAM, framebuffer relu et IRQ avant les pixels. Garder les options du [rendu moderne](PLAN-VDP-MODERNE.fr.md) et le [transport GPU](PLAN-IMAGES-GPU.fr.md) hors de la référence initiale.

### Découverte

Dans `saturn_machine.c`, suivre `bus_access`, `bus_copy`, `source_get` et les fetchs observés. Tester la chaîne secteur → RAM → copie → exécution, puis le remplacement du même PC par un autre fichier. Une adresse seule confond les superpositions. Conserver l’origine des octets et la variante effectivement lue.

- `alternate` inverse la condition. `irq_alt` retarde une IRQ prête du maître. `event_probe` essaie six valeurs de TVSTAT. Ces mécanismes ne prouvent ni l’exploration symétrique de l’esclave ni la couverture des attentes CD, SMPC et SCSP.
- `side_hash` inclut notamment l’esclave actif hors attente, les registres du 68000, les DMAC actifs et une partie du DSP SCU. Les phases libres sont volontairement filtrées. Vérifier par paires d’états si une attente productive est coupée, avant d’élargir la clé et de perdre la détection des boucles.
- Les instantanés différentiels (`keep`, `rewind`, `load_over`, `written_over`) accélèrent les reprises. Comparer leur résultat à une copie complète, y compris les sources RAM. Vérifier séparément file, débordement disque et reprise après interruption.

Repères du [journal de couverture](COUVERTURE.fr.md) à reproduire séparément. NiGHTS en 60 s à huit jobs donnait 29 850 octets naturels, 32 214 forcés et 212 registres sur 251. WipEout en une heure passait de 42,9 à 43,3 % du disque connu et de 11 à 3 passes tuées. Les tirages et la charge varient. Ne pas attribuer les 0,4 point au correctif sans répétitions appariées.

### Recompilation

Dans `../m0boy/recompiler/src/saturn_port.h`, une fonction C représente une région de blocs, avec variantes d’image et reconnaissance de boucles d’attente. Dans `saturn_port_core.h`, l’aiguillage, `port_budget` et `port_interp` restent nécessaires. Le choix selon les octets en RAM protège le code remplacé. Les chemins son 68000 et DSP SCSP ont leurs propres retombées vers l’interprétation. Les mesurer séparément des SH-2 et du DSP SCU.

C’est le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md). Même une campagne sans nouveau code trouvé ne démontrerait pas le [portage cible](../../RECOMPILATION-PORTAGE.fr.md). Celui-ci demande des fonctions du jeu, des registres locaux, des appels directs et une synchronisation aux attentes et événements observables. Le coût des périphériques et du rendu subsiste. Comparer à résolution et sortie audio fixes, puis isoler le coût de présentation selon [l’audit vidéo](AUDIT-PERF-2026-12-25.fr.md).

Pour les commandes, voir [NATIF](NATIF.fr.md), [les lots natifs](PLAN-NATIF.fr.md) et [la reprise NiGHTS](AUDIT-OPTIMISATION-NIGHTS.fr.md). Écarter les anciens `p1500.pads`. L’adaptation `n9c0.pads` dépend de `gen-n8`, du HLE et de l’allure 100. Une adaptation réussie ne valide pas la synchronisation du film original. Résoudre chaque film par `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py`, arrêter si non résolu. Utiliser une NVRAM neuve distincte par essai et conserver les entrées inchangées pour les comparaisons.

## Ordre de travail et critères de sortie

0. **F0 · Résoudre le test rouge Saturnus.** Reproduire avec les trois dernières commandes de A0. Comparer les profils 0 et 1 à cache identique. Dans `tests/test_sh2_timing.c`, distinguer le surcoût fixe `mul_extra` du pas complet `mul_step`. Dans `sh2.c` vers 1955, le chemin du multiplieur avec cache est commun aux deux profils. Tracer `ma_until`, `mm_until`, cycles et dette sur multiplication isolée puis enchaînée. Confronter à [SH2.md](cpu/SH2.md) et au code Saturnus avant de modifier le test ou le runtime. Sortie attendue, les deux cas expliqués et verts sur les quatre profils.
1. **F1 · Reproduire le risque 68000.** Partir de `tests/test_saturn_m68k_timing.c` et du cœur partagé. Générer une RAM son minimale avec vecteurs 4, 10 et 11, un encodage illégal et des instructions ligne A et F. Vérifier PC empilé, vecteur, cycles d’exception, progression du compteur d’échantillons et retour de la tranche sous délai. Comparer interprétation et code généré quand disponible. Rejouer les états WipEout archivés s’ils existent et consigner le premier opcode fautif. Ne rétablir aucun contournement sans divergence reproduite.
2. **F2 · Fixer les références.** Construire séparément les quatre profils. Capturer sur fixture puis NiGHTS le premier écart de PC maître/esclave, cycle, IRQ, bus, DMA, CD, son et vidéo. Utiliser `DEEPEEL_SAT_CHECKPOINTS` et `DP_SATURN_HWTRACE`. Distinguer arrêt par délai et divergence dans [SYNC](SYNC.fr.md). Pour chaque correction, conserver un cas avant/après et rejouer les témoins des anciens réglages.
3. **C1 · Qualifier la découverte.** Décliner chaque ligne du [catalogue commun](../../COUVERTURE.fr.md#2-catalogue-normatif-des-techniques) par ISA avec symbole, fixture et résultat. Commencer par branches retardées, IRQ des deux CPU, sondes, sauts indirects, tables indexées, graines statiques et écrasement RAM. Exiger les deux cibles attendues, la source exacte et la distinction naturel, forcé, inféré. Documenter chaque lacune technique.
4. **C2 · Vérifier la frontière.** À graine et budget de pas fixes, comparer un job continu à une interruption suivie de reprise, puis forcer le spool. Comparer les ensembles d’octets et de cibles, les chemins en attente et les saturations. En mode borné expliquer chaque perte, en mode illimité vérifier la conservation du travail différé. Pour le débit, répéter cinq fois à huit jobs, publier médiane et étendue, nouveaux octets par source, RSS, octets sur disque et délais dépassés.
5. **R1 · Mesurer le modèle fidèle.** Figer entrées, couverture, C généré et options. Comparer interpréteur et lecteur recompilé sur une séquence courte puis complète. Par CPU relever instructions natives et interprétées, sorties de région, motifs de repli, variantes et nouveaux octets de `found.code`. Réinjecter puis rejouer. Exiger les mêmes événements observables et publier le premier écart éventuel. Distinguer temps CPU, GPU, compilation et taille du binaire.
## Vrai portage natif

**Objectif de livraison R8.** À partir du disque fourni localement et des découvertes de couverture, générer un projet PC compilable dont le programme principal appelle directement les fonctions du jeu. Le joueur doit pouvoir démarrer, jouer jusqu’à la fin, sauvegarder et reprendre sans film ni interpréteur en cours de partie. Conserver le [mode fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) derrière une option pour les comparaisons et le diagnostic. Suivre le [contrat de portage](../../RECOMPILATION-PORTAGE.fr.md).

**État au 27 décembre 2026.** R2 à R9 restent à faire. NiGHTS est proposé comme premier titre en raison des captures existantes, WipEout comme contrôle indépendant. À chaque étape, comparer au même point de jeu les images, les sauvegardes et le son, puis localiser la première différence. Garder les entrées, la NVRAM initiale et les options de rendu identiques.

| Lot | Travail du générateur et du programme produit | Preuve de sortie |
|---|---|---|
| R2 · Attentes | Reconnaître les boucles des deux SH-2 qui attendent VBlank, HBlank, timer, dessin, DMA, CD, son ou drapeau partagé. Émettre des appels d’attente et inventorier les boucles ambiguës. | Sur une fonction pilote, comparer les sorties de boucle et les effets de bord. Tester une boucle de calcul qui doit rester intacte. |
| R3 · Temps | Retirer le décompte des cycles du code traduit. Avancer aux attentes et lectures sensibles au temps, à la trame ou à la ligne selon les effets du jeu. Servir les IRQ aux attentes et retours de boucle. | Inspecter le C et tracer l’ordre des IRQ sur une scène avec effet par ligne. Traiter explicitement les temporisations par boucle. |
| R4 · Périphériques | Résoudre les accès connus en appels natifs pour SCU, SMPC, CD, son et VDP. Copier directement les DMA compatibles et programmer leur fin. Préserver la visibilité intermédiaire si le jeu la teste. Garder le rendu VDP par shaders. | Comparer données relues, drapeaux et IRQ avant, pendant et après transfert, ainsi que l’image présentée. |
| R5 · Fonctions | Reconstruire les fonctions du jeu, conventions d’appel et valeurs vivantes. Émettre une fonction C par fonction, registres locaux, appels et retours C directs. Matérialiser l’état aux frontières. | Inspecter une chaîne d’appels imbriqués puis généraliser. Aucun passage par l’aiguilleur pour un appel résolu. Vérifier les retours après IRQ. |
| R6 · Concurrence et son | Exécuter le SH-2 esclave sur son fil, synchronisé aux échanges observables. Traduire les tâches 68000 et les programmes DSP utilisés ou fournir leur équivalent natif. | Répéter les mêmes entrées sous charges différentes. Comparer ordre des publications en RAM, commandes son, échantillons et absence de blocage. |
| R7 · Code dynamique | Garder les contrôles d’identité du code chargé ou modifié en RAM. Réserver l’aiguilleur aux cibles indirectes non résolues. Renvoyer les variantes manquantes vers la campagne de découverte, régénérer et rejouer. | Tester deux contenus au même PC et une cible inconnue. En diagnostic, restituer l’état au mode fidèle. En validation stricte, signaler tout repli et faire échouer le scénario. |
| R8 · Jeu complet | Construire depuis un répertoire vierge, puis tester démarrage à froid, menus, niveaux, transitions, échec, fin, sauvegarde et reprise. Ajouter des parties libres aux relectures déterministes. | Publier commandes, versions, scénarios, écarts, temps CPU/GPU, mémoire et taille. Exiger zéro instruction interprétée et zéro retour au mode fidèle sur tout le corpus, sans réadapter les entrées. |
| R9 · Généralisation | Régénérer un deuxième jeu avec le même outil. Isoler les particularités du premier titre et documenter les chemins encore inconnus. | Refaire les contrôles R2 à R8 sur le second titre et vérifier le premier après chaque changement commun. |

**Règle de validation.** Un seul repli observé laisse le scénario en mode hybride. Un parcours réussi qualifie ce parcours uniquement. Publier séparément les chemins non visités, les cibles indirectes restantes et les variantes inconnues. Mesurer le gain à rendu et audio constants après validation fonctionnelle.

## Journal de reprise

**A0 · 27 décembre 2026.** Sources lues à partir de deepeel `fc81ea15` et m0boy `b4c4baf2`. Arbre deepeel déjà modifié, notamment CMake et interfaces communes. Les deux premières commandes utilisent le build existant (`none`, Vulkan actif, `SATURN_PORT_DIR` vide), sans garantie de correspondance exacte des binaires avec ces révisions.

```sh
ctest --test-dir build -R 'saturn|sh2|^core$|^coverage$' -j4 --output-on-failure
ctest --test-dir build -R '^core$|^core_outputs$|^core_unbounded$|^core_spool_fallback$' --output-on-failure
d=$(mktemp -d /tmp/sat27.XXXXXX)
cmake -S . -B "$d" -DDP_SAT_COMPAT=saturnus
cmake --build "$d" -j4 --target test_sh2_timing
ctest --test-dir "$d" -R '^sh2_timing$' --output-on-failure
```

Résultats du build existant, 37/37 puis 4/4, soit 40 tests distincts (`core` commun). Vulkan exécuté. `saturn_native` compile `tests/saturn_native_ops.inc`, sans campagne de génération complète. Aucun jeu réel, film ou appareil physique testé pendant A0.

**Construction neuve Saturnus, échec à reproduire en F0.** Le patch VDP s’applique avec un décalage de 220 lignes. Configuration et compilation réussissent. Le test `sh2_timing` du profil 1 échoue sur le pas complet de `MUL.L` avec 2 cycles de plus que NOP pour 0 attendu. Ce résultat ne tranche pas entre attente périmée et erreur de timing.

**27 décembre 2026 · Extension du plan depuis `d8842222`.** R2 à R9 détaillent le portage jusqu’au jeu complet et sa reproduction. Aucun changement du runtime. La prochaine vérification reste F0.

**F0 · 27 décembre 2026.** Départs deepeel `5e27c659`, m0boy `b4c4baf2`.
[Commandes et traces du multiplieur](JOURNAL.fr.md#27-décembre-2026--f0--multiplieur-sh-2).
Recette A0 dans quatre builds distincts avec `DP_SAT_COMPAT` valant
`none`, `saturnus`, `ymir`, `yabause`. Seul Saturnus échouait.
Le test confondait le coût fixe nul avec le pas complet. Cache actif,
les profils 0 et 1 coûtent 3, 2 puis 6 cycles sur trois multiplications.
Test renforcé vert sur les quatre profils, runtime inchangé.
Prochaine action F1, générer la RAM son minimale et vérifier le retour
de tranche sur les vecteurs 4, 10 et 11.

**F1 · 27 décembre 2026.** Départs deepeel `d01f7ef0`, m0boy `b4c4baf2`.
[Commandes et résultats](JOURNAL.fr.md#27-décembre-2026--f1--exceptions-du-68000).
`ctest -R '^saturn_m68k_timing$'` passe sur les quatre builds F0,
avec et sans `DEEPEEL_SAT_SNDDBG=1`. Les trois exceptions prennent
40 cycles sur le bus Saturn et le premier échantillon arrive à 256 cycles.
Aucun état WipEout retrouvé. Prochaine action F2, capturer les traces
d’une même fixture sur les quatre profils avant de passer à NiGHTS.

**F2 · 27 décembre 2026.** Départs deepeel `fb887b81`, m0boy `b4c4baf2`.
[Commandes des quatre builds](JOURNAL.fr.md#27-décembre-2026--f2--traces-des-quatre-profils)
et [écarts](SYNC.fr.md#27-décembre-2026--f2--premiers-écarts-entre-profils).
`tools/saturn_profiles.py` sur deux trames CD puis deux fois 60 trames
NiGHTS HLE. Traces reproductibles par profil, première IRQ $41 à des PC
différents entre profils. Runtime inchangé. Prochaine action C1, rattacher
les branches retardées SH-2 au catalogue commun et vérifier sur fixture
les deux cibles, le slot de délai, la provenance et le statut des chemins.

**27 décembre 2026 · Revalidation F0 à F2.** Deepeel `06b184e6`, m0boy `699d0433`.
[Commandes et résultats](JOURNAL.fr.md#27-décembre-2026--revalidation-f0-à-f2).
Quatre builds neufs, 12 tests CTest et quatre contrôles Python réussis
après correction du coût attendu de BRA dans le test HBlank Saturnus.
CD 2 trames et NiGHTS 2 × 60 trames sans film. Seul HCNT change dans
les rapports de premiers écarts. Prochaine action C1, fixture SH-2 de
branche retardée avec les deux cibles, le slot, la source et le statut.

**À chaque avancée**, mettre à jour l’en-tête et ajouter ici la date, les deux révisions de départ, la configuration, les commandes, les résultats et les écarts. Lier le journal spécialisé et indiquer la prochaine action vérifiable. Inclure la mise à jour dans le commit du lot probant, puis faire une pause. Retrouver le commit du dernier bilan avec `git log -1 -- docs/platform/saturn/PLAN.fr.md` depuis la racine.

### 27 décembre 2026 · C1, première fixture SH-2

Départ deepeel `db98dccc`, m0boy `52141f4d`. Image plate à 0x06004000,
1 000 pas maximum, sans sessions ni attract. `cmake --build build --target test_saturn_delay -j6`
puis `ctest --test-dir build -R '^saturn_delay$' --output-on-failure` réussis.
Une fourche, slot commun, cible naturelle +0x10 et forcée +0x06.
Le saut indirect reste à qualifier séparément, voir le [journal](JOURNAL.fr.md)
et la [table des sources](COUVERTURE.fr.md).
Prochaine action C1, déclencher une IRQ sur chaque SH-2 et vérifier
les entrées de vecteur, les retours et la source `DP_SRC_IRQ` de la variante.

### 27 décembre 2026 · C1, IRQ des deux SH-2

Départ deepeel `9439d137`, m0boy `52141f4d`. Fixture plate, IRQ VBlank
déjà échantillonnées, 500 pas au total et 40 par chemin.
`cmake --build build --target test_saturn_irq -j4` puis
`ctest --test-dir build -R '^saturn_irq$' --output-on-failure`.
Vecteurs 0x40 et 0x43, RTE et retards 1 à 3 validés. Huit tests ciblés
réussis dans le [journal](JOURNAL.fr.md). Reste à couvrir les IRQ qui
naissent et sont prises pendant le même rattrapage de l’esclave.
Prochaine action C1, lire TVSTAT depuis une fixture SH-2 et vérifier
les quatre valeurs de la sonde, les cibles et la source `DP_SRC_PROBE`.

### 27 décembre 2026 · C1, sonde TVSTAT

Le test `saturn_tvstat` qualifie les quatre combinaisons de HBlank et
VBlank et les deux variantes PAL et ODD. Voir [la couverture](COUVERTURE.fr.md)
et [le journal](JOURNAL.fr.md). Prochaine action C1, reprendre le BF/S de
`fix_saturn.bin` et vérifier les deux destinations du JMP indirect aux
offsets 0x100 et 0x120, leurs sources et la valeur chargée dans le slot.

### 27 décembre 2026 · C1, JMP indirect après BF/S

`saturn_indirect` vérifie R1 après le slot et les deux cibles avec
`--no-taint-cut`. Par défaut le noyau coupe avant le JMP forcé.
Voir [la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action C1, qualifier `code_table` de `src/mach/sh2_isa.c`
sur une table de pointeurs longs lue par MOV.L @(R0,Rm),Rn puis JMP @Rn.
Comparer la cible exécutée et les entrées découvertes par la fermeture,
avec et sans fourches de table.

### 27 décembre 2026 · C1, tables de pointeurs longs

Depuis deepeel `2237c875` et m0boy `db4ae7a3`, la fermeture conserve les
32 bits des adresses SH-2. Trois cibles sur trois, quatrième hors borne
exclue, avec et sans fourches. Voir [le journal](JOURNAL.fr.md).
Prochaine action C1, qualifier la branche BRAF de `code_table` avec
MOV.W indexé et déplacements signés relatifs à PC + 4. Vérifier les
cibles avant et après la table, puis les graines statiques.

### 27 décembre 2026 · C1, déplacements BRAF

Depuis deepeel `e25f690c` et m0boy `db4ae7a3`, les trois cibles de la
table signée sont retrouvées avec et sans fourches. La quatrième reste
exclue. Voir [le journal](JOURNAL.fr.md) et [les sources](COUVERTURE.fr.md).
Prochaine action C1, qualifier `static_roots` de `src/mach/sh2_isa.c`
avec un prologue STS.L PR après RTS et son slot, un prologue isolé
témoin et une routine désignée par un pointeur aligné. Vérifier les
marques statiques en l’absence de chemin exécuté vers ces routines.

### 27 décembre 2026 · C1, graines statiques SH-2

Depuis deepeel `cc92bcbc` et m0boy `db4ae7a3`, deux routines candidates
restent provisoires et le témoin isolé reste absent. Voir [le journal](JOURNAL.fr.md)
et [la couverture](COUVERTURE.fr.md).
Prochaine action C1, écraser en WRAM une instruction de l’image avant
son exécution. Comparer avec un parcours sans écriture et vérifier
l’attribution des octets remplacés et de leurs voisins intacts.

### 27 décembre 2026 · C1, remplacement d’une instruction en WRAM

Depuis deepeel `4fc55746` et m0boy `db4ae7a3`, le mot remplacé sort de
l’image et les six octets voisins conservent leur source naturelle.
Voir [le journal](JOURNAL.fr.md) et [la couverture](COUVERTURE.fr.md).
Prochaine action C1, étendre `saturn_wram` à MOV.B sur l’octet haut puis
bas du mot et à une réécriture identique. Vérifier la provenance par
octet et distinguer le compteur par instruction de la couverture par octet.

### 27 décembre 2026 · C1, écriture partielle et réécriture identique en WRAM

Départ deepeel `77a72df0`, m0boy `915bacc6`. Quatre paires de fixtures
synthétiques (`wram_hi`, `wram_lo`, `wram_bytes`, `wram_same`) et leurs
témoins, sans sessions, 1 000 pas au total et 32 par chemin. Le test
`saturn_wram` vérifie la provenance par octet, R2 après le pas et l’état
intermédiaire haut puis bas. `exec_outside` ne regarde que l’octet de
tête : une écriture basse le laisse à 0 alors que l’octet modifié sort
de la couverture. `outside_rom` ignore désormais les octets encore
indexés dans l’image pour `exec_wram_rom` (1 avant filtre, 0 ensuite).
Voir [le journal](JOURNAL.fr.md) et [la couverture](COUVERTURE.fr.md).
Les 195 tests ciblés `core|coverage|saturn|sh2` réussissent (100 %,
`saturn_memmap_parity` sauté faute de table externe). Prochaine action
C1, décliner le catalogue commun pour Saturn avec symbole, fixture,
résultat et lacunes.

### 27 décembre 2026 · C1, catalogue commun pour Saturn

Départ deepeel `3c08bf50`, m0boy `915bacc6`. Les 44 lignes du catalogue
commun sont déclinées dans [la couverture](COUVERTURE.fr.md) : 10 ✅,
22 ◐, 7 ✗ et 5 sans objet, avec mécanisme, fixture ou test et résultat.
13/13 tests ciblés réussis ; aucun changement du moteur. Les lacunes
sont listées (sondes d'entrée, DMA sans test de couverture, coupes et
padding SH-2, frères et rejeu de tables, semis de vecteurs, arbre,
identité de film, mode humain, cartouche CS0) et les options retirées
du noyau sont nommées. Prochaine action C2, vérifier la frontière.

### 27 décembre 2026 · C2, frontière et reprise Saturn

Départ deepeel `1b7622df`, m0boy `915bacc6`. Fixture `fix_saturn_frontier.bin`
et test `saturn_c2` : un job continu, un borné interrompu puis repris, le
spool forcé et le mode illimité donnent les mêmes ensembles d'octets et de
débuts (38 octets, 19 débuts) ; la frontière bornée garde 4 états, dont 3
dans le spool, tous expliqués par la coupure `--max-total 6` sans perte.
Cinq essais à huit jobs sur `fix_saturn_cd.iso` : médiane 0,948 s
(étendue 0,362–4,521 s), RSS 541 384 Kio, disque 1 216 175 octets, 0/5
délai dépassé ; nouveaux octets par source stables (naturel 136, lecture
66, copie 36). Voir [la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action R1, mesurer le modèle fidèle (interpréteur contre lecteur
recompilé, puis réinjection).

### 27 décembre 2026 · R1, mesure du modèle fidèle

Départ deepeel `5f11dbcd`, m0boy `915bacc6`, compteurs m0boy `79019d32`.
Fixture `fix_saturn_cd.iso`, couverture courte 6 lignes (`short.sh2`),
projet fidèle `SATURN_FAITHFUL=ON` sans LTO. Interpréteur, natif et rejeu
réinjecté donnent les mêmes sorties et RAM sur 100 000 et 900 000 pas ;
`found.code` a 31 mots dont 25 nouveaux (50 octets), la réinjection en
échange 278 496 vers le natif sans nouvel octet. La variante patchée
donne 1 refus de garde et 1 repli `variant`, sortie/RAM identiques.
GPU 0, compilation 56,2/57,9 s, binaire 2 441 832 octets. Voir
[la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action R2, reconnaître et inventorier les attentes SH-2.

### 27 décembre 2026 · R2, attentes SH-2

Départ deepeel `527dfc60`, m0boy `79019d32`, changement m0boy `9cde8302`.
Les huit catégories d'attente (VBlank, HBlank, timer, dessin, DMA, CD,
son, drapeau partagé) sont reconnues par `wait_kind` et inventoriées avec
les ambiguës dans `port_waits.txt` ; les appels d'attente portent leur
catégorie. Le pilote couvre les huit catégories, une boucle ambiguë et
une boucle de calcul intacte ; `saturn_wait` et `saturn_port_cuts`
réussissent (2/2). Sur `cd.sh2`, six boucles `cd` et une ambiguë.
Voir [la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action R3, retirer les cycles du code traduit et tracer les IRQ
sur une scène à effet par ligne.

### 27 décembre 2026 · R3, synchronisation native et IRQ par ligne

Départ deepeel `6e36a8b2`, m0boy `9cde8302`, changement m0boy `9c139ba5`.
Le C natif sans cycles (`SATURN_NATIVE_SYNC`) est inspecté après
préprocesseur : `P_COST` nul, `P_IDLE`/`P_WAIT`/`P_DELAY` vers le runtime.
La scène pilote à effet par ligne donne 224 IRQ HBlank en ordre puis
1 VBlank sur une trame, compteurs WRAM 224/1 ; la boucle de 100 tours
passe par `port_delay` (1 appel natif contre 302 interprétés) avec le
même état final. Voir [la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action R4, périphériques natifs et comparaison avant/pendant/
après transfert.

### 28 décembre 2026 · R4, périphériques natifs et fin de DMA programmée

Départ deepeel `b615c8aa`, m0boy `9c139ba5`, changement m0boy `2f91b234`.
Travail repris dans les worktrees `m0boy-r4` et `memscan-r4` sur
`plan-saturn` (la copie principale était passée sur `plan-pub`), build
`/run/media/m/Windows/nights/br/plan/m0-r4`. Les accès aux registres des
cinq familles à adresse littérale connue deviennent des appels directs
`P_*_DEV` (25 sites, 16 adresses) ; la DMA compatible copie directement
et sa fin IRQ/IST est programmée à l'échéance calculée. Le pilote
`saturn_dev` compare les données relues, drapeaux et IRQ avant, pendant et
après le transfert, et l'image VDP2 rendue (`F80000` → `0000F8`) ;
4/4 tests ciblés réussis. Voir [la couverture](COUVERTURE.fr.md) et
[le journal](JOURNAL.fr.md). Prochaine action R5, fonctions C, registres
locaux et appels directs.

### 28 décembre 2026 · R5, fonctions C directes et registres locaux

Départ deepeel `57e5d4e6`, m0boy `2f91b234`, changement m0boy `14854692`.
Une fonction C par région, registres SH-2 en locales matérialisées aux
frontières, appels `BSR` résolus émis en appels C directs après
`port_region_ready` avec repli `port_call` sinon (compteurs directs 3,
aiguilleur 0 sur le pilote). Le pilote `saturn_fn` vérifie la chaîne
imbriquée main→F1→F2→F3 (R0=63, R4 conservé), la sauvegarde de PR et le
retour après 224 IRQ HBlank. 7/7 tests ciblés réussis. Voir
[la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action R6, SH-2 esclave sur son fil et équivalents son.

### 28 décembre 2026 · R6, fil dédié au SH-2 esclave et son sous charge

Départ deepeel `fa30b56f`, m0boy `14854692`, changement m0boy `57b5cfda`.
Le SH-2 esclave s'exécute sur un fil dédié synchronisé par tâches
sérialisées (264 tâches, identifiant de fil distinct) ; maître et esclave
publient M1/S1/M2/S2/M3 dans un journal identique sous 0 et 2 fils de
charge, avec boîte aux lettres, drapeaux et 737 échantillons audio
d'empreinte `8c4a221ed8a82d87`. Une tâche 68000 générale est traduite par
`port_sound.c` et `saturn_dsp_port` valide 24 programmes DSP contre
l'interpréteur ; 8/8 tests ciblés réussis. Voir [la couverture](COUVERTURE.fr.md)
et [le journal](JOURNAL.fr.md). Limite : fil sérialisé sans recouvrement
parallèle, donc pas de gain mesuré. Prochaine action R7, code dynamique
et replis.

### 28 décembre 2026 · R7, identité dynamique et rejeu des variantes

Départ deepeel `0a5957f4`, m0boy `57b5cfda`, changement m0boy `86062669`.
Les appels indirects résolus appellent la fonction C native via
`port_resolve_fn` (compteur indirects) et l'aiguilleur reste aux cibles
inconnues. Les replis sont comptés par cause et signalés sous
`SATURN_PORT_STRICT`. Le pilote `saturn_r7` teste deux contenus au même PC
et une cible inconnue, puis `saturn_r7_replay` régénère depuis le fichier
`miss.txt` et rejoue : la variante et la cible découverte deviennent
natives, une nouvelle cible reste signalée. 10/10 tests ciblés réussis.
Voir [la couverture](COUVERTURE.fr.md) et [le journal](JOURNAL.fr.md).
Prochaine action R8, construire et éprouver le jeu complet.

### 28 décembre 2026 · R8/R9, essai borné et écarts mesurés

Départ deepeel `600e8a67`, m0boy `86062669`. Profil NiGHTS partiel
(64 002 lignes) + `nights.edits` : 1 255 régions / 68 016 instructions /
12 parties, 121 attentes non reconnues. Build headless dans
`br/plan/m0-r8` et essai 300 trames d'entrée nulle : arrêt trame 186,
1 049 312 aiguillages dont 295 050 interprétés (28,1 %), 31 soupapes,
549 instructions manquantes ; essai strict 20 trames repli à 0x06000794.
R8 est **non satisfait** (zéro interprété/repli absent, aucun parcours
menus→fin ni sauvegarde/reprise, profil partiel, mode fidèle non
comparé). R9 est **non commencé** (aucun profil/build WipEout malgré le
disque hors dépôt). Voir [la couverture](COUVERTURE.fr.md) et
[le journal](JOURNAL.fr.md). Les 10 tests synthétiques R2–R7 restent
verts. Prochaine action : couverture complète du jeu et budget disque
avant toute construction R8.
