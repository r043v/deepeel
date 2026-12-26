# Plan GP32 et GBA

**Reprise prioritaire** — [Natif temporaire pendant l’exploration](#reprise-prioritaire--natif-temporaire-pendant-lexploration). Cette consigne remplace les anciennes listes de reprise.

Écrit le 23 décembre 2026 par Claude à la demande du propriétaire, après lecture du
[journal ARMv4T](ARMv4T.fr.md) (jalons 1 à 38) et du code publié. Ce fichier donne l'**ordre
de travail** ; le journal garde les preuves. L'agent qui avance coche ici et consigne là-bas.
Un point qui se révèle faux se corrige ici, avec la mesure qui le montre.

## But et mesure

Une vraie recompilation : le binaire exécute du C issu du programme, sans décoder ni appeler
un pas générique par instruction. Chaque étape de l'AOT publie trois nombres, sur un parcours
fixe (Pinball Dreams, jalon 32, reprise à la trame 1600) :

- instructions hôte par instruction ARM émulée (`perf stat -e instructions:u`) ;
- part des instructions exécutées hors du C spécialisé (repli et gestionnaires génériques) ;
- état final (registres, CPSR, SDRAM, image) identique à celui du cœur commun.

Sans ces nombres, « spécialisé » ne dit rien du gain.

## Contrat GP32 actualisé

Le CPU exécute chaque instruction, y compris les attentes. L’hôte reprend
la main au début du VBlank. Les régions et les sauts directs suivent le
modèle Saturn. Le décompte par bloc prévu initialement en A.5 est retiré.
Une comparaison doit désormais vérifier aussi l’égalité des nombres de pas
et l’absence de pas sautés. Voir les [preuves](ARMv4T.fr.md#jalon-39--profil-gp32).

## État initial au jalon 38

- Le cœur commun remplace les anciens interpréteurs (jalons 22 et 23). C'est acquis.
- `recompiler/src/system/gp32_aot.cpp` émet des pages où chaque instruction passe par `STEP`
  ou `COLD`. Une partie de Thumb et de l'ALU est spécialisée. Le reste passe par `gp32_arm` et
  `gp32_thumb`, qui partent encore du mot d'instruction (`arm920t_aot.inc`).
- Deux générateurs (C++ et Python) doivent rester identiques : chaque jalon est écrit deux fois.
- GBA : bus, LCD (compteurs), IRQ et délais Game Pak. Ni image, ni temporisateurs, ni DMA,
  ni son, ni BIOS, ni jeu lancé.

## Ordre de travail

### A. Mesurer, puis finir la recompilation ARM (prioritaire)

1. [x] Mesure de départ avec les trois nombres ci-dessus, et liste des gestionnaires génériques
   triés par nombre d'exécutions. Traiter les suivants dans cet ordre, pas par famille d'encodage.
2. [x] Garder un seul générateur, le C++, et retirer l'émission Python.
   Le lanceur Python compile le pilote C++17 et lui transmet les arguments (jalon 43).
3. [x] Déplacer l'émission des instructions dans `recompiler/src/cpu/armv4t/`, comme
   `recompiler/src/cpu/m68k/` : la GP32 et la GBA doivent partager cet émetteur.
4. [x] Transferts ARM et Thumb simples et multiples, multiplications, BL.
5. [x] Une fonction C par région plutôt qu'un répartiteur par page : registres en variables
   locales, drapeaux calculés seulement s'ils sont lus, sauts internes en `goto`, contrôle du budget après
   chaque instruction. Le découpage s’inspire de `saturn_emit_port`.
   Le jalon 45 garde les résultats en variables locales sur les suites d'opérations entre registres, branchement
   direct final compris, dans une ligne du cache d'instructions : 123,13 instructions hôte par pas sur Pinball Dreams,
   contre 246,30 au jalon 44. Sans MMU ni cache (jeux lancés en HLE), le code est lu directement en RAM : Her Knights
   passe de 28,7 (interprété) à 84,5 millions d'instructions par seconde. Optimisation possible, non faite : étendre les suites aux accès mémoire
   et aux bits NZCV inutilisés, dont l'élimination dépend du compilateur hôte.
6. [x] Accès RAM directs quand la traduction est connue, chemin complet sinon. Les fautes, les
   IRQ et le code modifié doivent garder un repli exact vers le cœur commun.
7. [x] Journal des adresses exécutées hors du C, réinjectable à la génération suivante.

### B. GBA : obtenir une première image

L'ordre vise un jeu visible, pas la perfection au cycle. Au-delà du jalon 38, les délais fins
attendent qu'un programme réel en dépende.

1. [x] Quatre temporisateurs (cascade, IRQ) et quatre canaux DMA (immédiat, VBlank, HBlank).
2. [x] Manette (KEYINPUT, KEYCNT) et HALT.
3. [x] Services BIOS en C (HLE), sans octet du BIOS : attente d'interruption, division, copies,
   décompressions, affines. `--bios FICHIER` garde le vrai BIOS comme témoin.
4. [x] Rendu par ligne : modes 3, 4 et 5, puis fonds texte, objets, fonds affines, fenêtres
   et mélanges.
5. [x] Hôte sans fenêtre (captures PPM, entrées rejouées), puis fenêtre dans la pile de rendu commune.
6. [x] Sauvegardes SRAM, Flash et EEPROM.
7. [x] Son : DMA A/B, puis les quatre canaux hérités de la Game Boy, en réutilisant l'existant.
8. [x] File de prélecture et délai du contrôleur d'IRQ, avec les suites publiques comme témoins.

État au 24 décembre 2026 : scores des suites publiques, aux attendus relevés sur console, et écarts restants dans
`docs/GBA.fr.md` de m0boy. Limite connue : les films TAS essayés se désynchronisent avant la fin.

### C. GBA dans deepeel et dans m0recomp

1. [x] Machine `gba` dans deepeel : registres, cartouche, fourches et sorties pour la
   recompilation, avec les techniques de [COUVERTURE.fr.md](../../COUVERTURE.fr.md).
2. [x] Projet GBA dans m0recomp sur l'émetteur de A.3.
3. [x] Comparaison interprété / natif sur plusieurs jeux : mêmes pas, état, images et son sur la suite 240p
   (9 000 trames), Super Mario Advance 2 (12 000) et A Link to the Past (19 005, 0,0019 % interprété).

### D. GP32 : jouable sur la console

1. [x] Mesures sur hôte de A, puis binaire AKA : construit et exécuté dans l'émulateur seulement, à 20 % de la
   vitesse réelle. Aucun essai sur la console.
2. [x] Pas de division obligatoire dans le code destiné aux cibles sans division matérielle (`M0_GP32_DIVIDE=0`,
   mêmes états et même coût sur hôte, jalon 45).
3. [x] Un deuxième jeu que Pinball Dreams : Her Knights (GXB), 1,2 milliard d'instructions, même état final en
   natif et en interprété, 0,000 % interprété.

A et B sont indépendants. Commencer par A.1 à A.3, puis alterner. C attend A.3 et B.5.

## Règles de travail en parallèle

- Claude travaille sur la Saturn dans d'autres copies de travail. Ne pas toucher à
  `targets/saturn/`, à `docs/platform/saturn/` ni à `recompiler/src/cpu/m68k/`.
- Avant chaque publication : `git fetch`, rebase sur la branche distante, jamais de push forcé.
- Fichiers communs (`CMakeLists.txt`, projets de console) : petits changements, commit séparé.
- Commits par chemins explicites, signés par l'agent. Aucun BIOS, aucune ROM, aucune sortie
  de jeu dans les dépôts. Les émulateurs tiers servent de témoins, jamais de source de code.
- Un jalon = un changement mesurable. Regrouper les encodages voisins plutôt que publier un
  jalon par famille d'instructions.

### E. Suite ARM et vidéo GBA

1. [x] [Mesure du PPU et estimation Vulkan HD](GBA-VIDEO.fr.md).
   Garder le logiciel comme référence. Le rendu HD reste à prototyper.
2. [x] Éliminer le redécodage de MRS/MSR, SWI et MCR/MRC, vérifier les deux cibles.
3. [x] Ventiler les replis restants par PC et par cause avant de les traiter.

## Reprise après pause du 26 décembre 2026

Lire les jalons 46 à 48 du [journal](ARMv4T.fr.md). Consigne du propriétaire :
chaque pas interprété indique de la couverture à recompiler. Documenter et
commiter chaque avancée, pause pour nettoyage de contexte sous 70 %.

1. Lire `/tmp/profile47.log`, `/tmp/profile47/native/counts`, puis
   `/tmp/profile47/report.txt` et `fallback.txt` quand le comptage est fini.
   Profil lancé avant la pause. Vérifier 850 VBlank, état, pas, taux hors C,
   compteur hôte et noter les résultats. Si nécessaire relancer depuis deepeel
   avec un dossier neuf, tant que les entrées externes sont disponibles :
   ```bash
   d=/tmp/tmp.gb7M8nTwIu
   CC=clang python3 -B tools/gp32_profile/profile_gp32.py "$d/bios" "$d/card" "$d/build/state1600" /tmp/gp39/inputs /tmp/profile47-reprise
   ```
2. Vérifier `/tmp/dp48build.log` et `/tmp/dp48tests.log` (compilation deepeel
   et CTest ciblé lancés). Relancer au besoin `cmake --build build --parallel 2 --target deepeel`
   puis `ctest --test-dir build -R 'gba|gp32' --output-on-failure`. Dans m0boy,
   le dernier m0recomp a été reconstruit. Repasser `CC=clang python3 -B tests/test_gba_native.py "$PWD/build/bin/m0recomp"`
   et `python3 -B tests/test_gp32_native.py "$PWD/build/bin/m0recomp" "$PWD"`.
3. Réinjecter les manques GBA sur parcours longs. Vérifier aussi les cartes
   issues de l'éclaireur et leur fusion. Aucun résultat à zéro sur un parcours
   ne garantit les autres. Ne pas modifier les travaux Saturn en parallèle.

## Reprise après le jalon 49

Le [journal](ARMv4T.fr.md#jalon-49--boucles-natives-jusquau-prochain-événement)
donne les nouvelles références, 58,84 instructions hôte par pas sur Pinball
Dreams et 79,53 sur Super Mario Advance 2. Les profils viennent des parcours
mesurés. Vérifier ensuite les cartes issues de l’exploration autonome et les
parcours longs, en particulier le rejeu complet de 6214M. La prélecture
créditée de BizHawk garde ses délais individuels.

## Reprise prioritaire — natif temporaire pendant l’exploration

**Consigne du propriétaire, 26 décembre 2026.** Dès qu’il dispose d’une
couverture minimale, deepeel **doit générer automatiquement un natif rapide
temporaire et s’en servir pour la suite de la même exploration**. La génération
du projet final et les mesures de rejeu hors ligne ne remplissent pas cette
obligation. La GBA doit à terme fonctionner sans fichier BIOS. Avancer en HLE
par défaut et garder le BIOS local comme témoin facultatif.

**Jalon 51 — première intégration GBA HLE sous Linux.** Voir les
[mesures et limites](ARMv4T.fr.md#jalon-51--natif-temporaire-gba).
Le basculement automatique fonctionne par instruction.

**Jalon 52 — branches natives et cache par machine.** Voir les
[contrôles, mesures et causes de l'absence de gain](ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine).
Parité sur fixture et sur The Minish Cap (HLE, BIOS, rejeu de 6214M) à un
travailleur ; à deux, le témoin lui-même n'est pas reproductible. Le natif
ne gagne rien encore : 10 % des pas en session ininterrompue, table de
16 384 sites saturée. La couverture reste prioritaire sur le temps.

- [x] Collecte commune aux clones, émission asynchrone des opérations ALU
  ARM et Thumb admissibles, publication et enrichissement en cours de parcours.
- [x] Comparaison sur fixture avec réécriture en RAM, deux travailleurs et
  reprise dans un autre processus.
- [x] Branches ARM (`B`, `BL`, `BX`) et Thumb (`B`, `Bcc`, `BL`, `BX`),
  changements de mode et remplissage du pipeline ; campagnes avec fourches
  et IRQ comparées au témoin.
- [ ] Jalon 53 — accès mémoire natifs : `LDR`/`STR` ARM et Thumb par
  l'émetteur commun, avec les observateurs, les cycles, le DMA et la
  détection des copies ROM→RAM du runtime.
- [ ] Jalon 54 — accélération effective : recherches et transitions par
  instruction, table des sites, blocs avec sorties aux événements et aux
  points de fourche ; mesure sur ROM réelle, compilation comprise, avec et
  sans natif.
- [ ] Jalon 55 — campagnes et travailleurs : portage des remontées Windows
  (`/run/media/m/Windows/nights/ms-snes/docs/REMONTEE-WORKERS.fr.md`),
  images, instantanés interprocessus et reprise, modules natifs partagés
  entre travailleurs.
- [ ] Jalon 56 — GP32 : le même mécanisme sur le cœur ARM920T commun, en
  gardant le bus GP32 et les versions du code RAM ; puis les autres
  plateformes applicables.

### Cahier des charges du jalon 50

1. Suivre le chemin de `deepeel gba explore` dans `src/deepeel.c`,
   `src/mach/gba_machine.c` (`step_one`, observateurs, clones) et le noyau
   commun. Aujourd’hui `--code` est écrit après `dp_cli_run`. Prélever en cours
   de campagne un premier ensemble de blocs exécutés et réutilisés. Définir,
   mesurer et journaliser le seuil de déclenchement. Inclure les modes ARM et
   Thumb et les versions du code RAM.
2. Réutiliser l’émetteur commun de m0boy (`recompiler/src/system/gba_aot.cpp`,
   `targets/gba/runtime/gba_aot_code.h`). Produire rapidement un module
   temporaire propre à la campagne. Continuer à explorer pendant la compilation
   puis publier le module à un point sûr entre travailleurs. Garder la machine
   courante, ses états, la file, les fourches et les budgets.
3. Le natif doit rester observable par le noyau. Préserver les deux issues
   des conditions, les IRQ, DMA, événements, accès, copies et compteurs par
   instruction. Un rejeu opaque par trame perdrait ces observations. En cas de
   mot modifié ou de trou, reprendre au PC exact avec le cœur commun, relever
   la nouvelle couverture et enrichir le natif. Signaler les échecs de compilation.
4. Prouver sur fixture que le premier module est chargé **avant la fin** du
   parcours, sert aux chemins suivants et accepte les nouveaux mots RAM.
   Comparer à exploration identique sans accélération, puis mesurer le temps
   total compilation comprise, les pas natifs et les replis. Tester le mode
   multi-travailleur et la reprise. Respecter les contrats d’AGENTS.md,
   notamment CTest complet pour une modification de `src/explore/core.c`.

### Calculs du jalon 50 à relever si les fichiers existent encore

Ces mesures hors ligne sont secondaires. Ne pas attendre leur fin pour
commencer le natif temporaire. Commits deepeel `93ff4fc7`, m0boy `96d8e68`.
Les quatre tests deepeel GP32/GBA, les cinq tests C GBA et
`tests/test_gba_native.py` de m0boy passent après reconstruction.

Dans `/tmp/j50`, les commandes déjà lancées comparent deux paires de traces
pour 6214M. Vérifier la présence de **286 444 lignes par trace**, les bilans
finaux et les compteurs avant de conclure. Les fichiers temporaires peuvent
disparaître. Ne pas versionner les cartes ni les images.

```bash
cd /tmp/j50
wc -l ref tr final no finalhle
cat log aot result no.log resulthle
cmp ref tr && cmp ref final
cmp no finalhle
wc -l left lefthle
python3 stats.py
```

`ref` et `tr` sont les témoins avec BIOS, interprété et natif initial.
`merge` compile les cartes autonomes avec la carte initiale et les manques,
puis produit `final`. `no` est le témoin HLE sans BIOS. `mergenobios` utilise
la carte autonome HLE et `no.map` pour produire `finalhle`. Les scripts se
lancent depuis la racine de deepeel, avec `env` et les sources temporaires
du jalon 49. Si la session est perdue, revalider d’abord la publication avec
`tools/tasmeta.py`. Un fichier de trace incomplet ou deux fichiers vides
ne prouvent aucune concordance. Chaque comparaison porte sur un même mode
de démarrage. La synchronisation du film HLE face à BizHawk reste à établir.
