# Plan GP32 et GBA

**Une étape par session, GBA comme GP32.** Après les vérifications,
mettre à jour le journal et la reprise, puis s’arrêter pour le clear.
Vérifier les révisions avant de choisir le jalon. La référence memscan
`dee7d967` contient déjà les validations GP32 58 et 59.

Voir le [plan de reprise GBA](../gba/PLAN.fr.md) pour le cœur, la recompilation et la vidéo.

<a id="contexte-permanent"></a>
## Contexte permanent — audit GBA/GP32 du 27 décembre 2026

**Lire cette section en premier après tout clear ou compaction.** Elle donne
l'état vérifié des dépôts, les résultats acquis, les limites et la prochaine
action vérifiable. Les sections plus bas sont conservées comme archive :
leurs anciennes cases `[ ]` ne décrivent pas l'état courant et ne doivent pas
être relues comme des jalons ouverts. À chaque étape, remplacer la date, les
révisions, les résultats, les écarts et la prochaine action dans cette
section, consigner les preuves dans le journal concerné, puis s'arrêter.

### Dépôts et provenance au 27 décembre 2026

| Dépôt | Travail local | Référence | Écart et conséquence |
|---|---|---|---|
| memscan | `master` `6679269b` + arbre de travail modifié | `origin/master` `83103eea` | local 8 commits d'avance et 102 de retard, base `6b6bf015`. `origin/master` porte les validations GP32 58–59, `pinball-hle.txt` et les fixtures/outils associés ; la branche locale porte les commits Saturn et le plan GBA résumé ; les travaux GBA V28–V35 sont non commités dans l'arbre de travail. |
| m0boy | `main` `b4c4baf2`, propre pour GBA/GP32 | `origin/main` `e217a24e` | local 0 d'avance et 202 de retard. La branche locale `gba-plan` `4c71848e`, base des archives de patches V1–V31, est aussi 108 commits derrière `origin/main`. |

**Travail à ne pas perdre dans memscan** (non commité) :

- GBA V28–V35, unique à cette session : `CMakeLists.txt`, `src/core/dpmachine.h`,
  `src/deepeel.c`, `src/mach/gba_machine.c`, `src/mach/gba_video/` (nouveau),
  `tests/CMakeLists.txt`, `tests/fixtures/gba.py`, `tests/gba_video_choice.py`
  (nouveau), `tools/gba_profile/` (nouveau), `docs/platform/gba/PLAN.fr.md`,
  `PLAN-GBA-VULKAN.fr.md`, `JOURNAL.fr.md`.
- Déjà présents à l'identique dans `origin/master`, donc simples doublons dans
  l'arbre de travail : `src/mach/ws_machine.c` (renommage
  `ws_machine_state_hash`), `tools/gp32_profile/replay.c` et
  `tools/gp32_profile/test_direct.py` (capture de trames). Ils disparaîtront ou
  rejoindront la référence lors de la réconciliation, sans perte.
- Sans rapport avec GBA/GP32, ne pas y toucher : `304 Saturn Bomberman (U).deepeel/`,
  `bomber_t1.srm`, `docs/platform/saturn/AUDIT-YABASANSHIRO.fr.md`, `input.txt`.

**m0boy `origin/main` contient déjà et le checkout local n'a pas** : le backend
Vulkan commun et ses captures (`49c6da6e`, `4d7d94dc`, `2f9af816`, `cd267ff7`),
la vidéo GBA amont V1–V5 et le lecteur PC (`1403e343`, `52c7588b`, `66bc4c5f`,
`61c2a9bf` mode `--no-pixels`), l'audio GP32 fidèle par défaut (`c9a23f91`),
la reconnaissance des boucles à cheval sur deux lignes de cache (`5becd840`)
et le saut natif GP32 borné aux tours complets avant événement (`fdc03456`).
Le checkout local `b4c4baf2` garde donc l'ancienne approximation audio GP32
(`audio_fed` actif par défaut) et l'ancien saut natif, et ne peut pas être
présenté comme validant les jalons 58–59 de la référence.

**Architecture actuelle de deepeel** :

- GP32 : `deepeel_gp32` prend le runtime de `../m0boy/targets/gp32/runtime` ;
  tant que le checkout reste à `b4c4baf2`, deepeel hérite des manques ci-dessus.
- GBA : comme `src/mach/gba_video/gba_bus.c` existe, CMake compile le runtime
  **copié et patché** dans `src/mach/gba_video/` (base m0boy `origin/main` avec
  V1–V5, puis V6–V32, dont les macros V30 et la file de capture V31/V32) au lieu
  de `m0boy_machine(deepeel_gba gba ...)`. `../m0boy` fournit encore les en-têtes
  ARMv4T/GBA, `gba_aot_code.h` et le runtime GP32. `gba_boot.c` et `gba_play.c`
  ne sont pas compilés dans deepeel. Le test `gba_regs_parity` lit encore
  `../m0boy/targets/gba/runtime/gba_bus.c` (ancien) et non le fichier vendorié
  réellement compilé : il devra être pointé sur `src/mach/gba_video/gba_bus.c`
  ou exécuté après retour des patchs dans m0boy.
- Vidéo GBA : `--video soft|vulkan|compare` (`DEEPEEL_GBA_VIDEO` en secours),
  `BUILD_GBA_VULKAN=ON` dans le `build/` courant (Vulkan et `glslangValidator`
  trouvés). `video_machine`, `gba_capture_attach_bus` et la capture active sont
  des singletons ; `gba_clone` crée une instance sans `video_setup`. Le mode GPU
  n'est donc validé qu'à `--jobs 1` : les clones multi-travailleurs restent en
  logiciel et ne doivent pas être annoncés comme couverts par Vulkan.

### État vérifié le 27 décembre 2026

**GBA** :

- Exploration : machine `DpMachine`, pages de 1 Kio, provenance du code copié
  en RAM vers la cartouche, BIOS HLE ou réel, multiboot, TAS VBM/BK2,
  `--ram-profile`, instantanés autonomes, fourches d'IRQ et pavé.
- Natif temporaire : `gba_native.cpp` / `gba_native_emit.cpp` compilent ALU,
  branches ARM/Thumb et blocs à la volée ; `gba_native_check` compare au cœur
  sur programmes aléatoires ; `M1`, `M2`, `A1`–`A4` sont dans le journal. Ce
  n'est pas encore le portage natif : les compteurs et le coût par pas restent.
- Vidéo V1–V35 : démontrée dans l'arbre de travail, sources dans
  `src/mach/gba_video/` et patches dans `tools/gba_profile/`. `soft` est le
  défaut ; `vulkan`/`compare` sont explicites ; V23 reste expérimental et non
  activé en lecture ; le cache de tuiles V30 est rejeté (+27,13 %), les listes
  actives (−0,048 %) et SIMD SSE2 (−0,951 %) restent sous macro. V35 garde SDL
  par défaut : la composition GPU et l'attente de présentation dominent sur
  les trames lentes.
- Limites GBA : capture GPU mono-machine (`--jobs 1`), fixture synthétique
  `fix_gba_video.gba` en mode 3/HBlank/DMA/pavé (les modes 0 à 5 et effets
  sont couverts par les tests m0boy amont), `gba_regs_parity` décalé du
  runtime vendorié, runtime GBA dédoublonné entre `src/mach/gba_video/` et
  `m0boy` (à replier dans m0boy lors de la réconciliation), mesures V5/V28 sur
  cartouches réelles faites sur l'archive `4c71848e` et non rejouées ici.

**GP32** :

- Exploration : ARM920T + S3C2400X01, 170 entrées du registre (test
  `core_gp32` : 170/170), 32 sources d'IRQ, image de SDRAM après sonde, HLE ou
  BIOS réel, carte SmartMedia, instantanés `shots` PNG, références statiques,
  sessions aléatoires/attract. Pas de film TAS pour cette console.
- Portage natif : le modèle fidèle reste la référence. `M0_ARM_PORT_CLOCK`
  regroupe les décomptes de cycles mais ne supprime pas encore le comptage :
  l'étape 3 du [portage](../../RECOMPILATION-PORTAGE.fr.md) est ouverte.
  La référence `origin/master` / `m0boy origin/main` documente j58 terminé
  (attentes ARM stables invariantes, tours complets, phase préservée, arrêt
  avant événement, boucle à cheval sur deux lignes de cache) et j59 terminé
  (parcours HLE direct Pinball Dreams 1800–2200, 400 VBlank, 173 719 couples
  stéréo, EEPROM et SDRAM concordants, audio DMA relu à son échéance). Le
  checkout local ne contient pas les corrections m0boy correspondantes :
  synchroniser puis revalider avant de cocher quoi que ce soit localement.
- Limites GP32 connues : horloges approximatives, USB/MMC/UART/SPI sans pair
  complet, lancement direct avec BIOS réel bloqué sur certains titres,
  écriture carte au démarrage (Her Knights en lecture seule), services HLE
  inconnus listés en fin de rapport. Le seul jeu GP32 extrait dans `roms/gp32/`
  est `Pinball_Dreams.fxe` (`gdlTest.fxe` est une application de test ; Her
  Knights n'est qu'en archive) : il manque un second parcours jouable direct
  pour l'étape 6.

**Commandes et résultats du 27 décembre 2026** (depuis memscan, `build/` existant,
`M0BOY_DIR=/home/m/dev/memscan/../m0boy`, `BUILD_GBA_VULKAN=ON`) :

```sh
ctest --test-dir build -R '^(arm_isa|core_gp32|core_gba|gba_video_choice|gp32_regs_parity|gba_regs_parity|arm_poll|gba_native_check|gba_live_native)$' --output-on-failure
ctest --test-dir build -R '^core_outputs$' --output-on-failure
python3 -B tests/gba_regs_parity.py build/deepeel ../m0boy
python3 -B tests/gp32_regs_parity.py build/deepeel ../m0boy
cmake -S tools/gp32_profile -B /tmp/gp32-audit -DCMAKE_BUILD_TYPE=Release -DM0_GP32_LTO=OFF
cmake --build /tmp/gp32-audit --target replay emit -j6
ctest --test-dir /tmp/gp32-audit --output-on-failure
```

Résultats : 9 tests GBA/GP32/ARM sur 9 passés (`arm_isa`, `core_gp32`,
`core_gba`, `gba_video_choice`, `gp32_regs_parity`, `gba_regs_parity`,
`arm_poll`, `gba_native_check`, `gba_live_native`), `core_outputs` passé,
parité registres GBA `40 offsets, 0 missing`, parité GP32 `12 bases, 0 missing`,
`gp32_direct` et `gp32_waits` 2 sur 2. Ces deux derniers tests locaux utilisent
encore l'ancien `test_waits.py`/`wait_exits.c` et `m0boy b4c4baf2` ; les
fixtures d'`origin/master` (cache line, arrondi de tour, `--no-pixels`) n'ont
pas tourné ici. `test_gba_waits.py` n'est pas enregistré dans le build local
tant que `M0RECOMP` n'est pas configuré.

**Errata documentaires** : les sections historiques de ce plan gardent des
cases `[ ]` pour j53–j56 et la phrase « les films TAS essayés se
désynchronisent » alors que le journal GBA du 24 décembre documente Minish Cap
6214M rejoué en entier et que la référence GP32 marque j56–j59. Le journal GBA
garde aussi la mention historique « multiboot pas encore accepté » (section
0.612.0) contredite par la section 0.614.0. `HISTORIQUE.fr.md` n'a pas encore
reçu M1/V1–V35 ni GP32 j57–j59. Ne pas s'appuyer sur ces lignes anciennes.

### Prochaine action vérifiable

**Étape A — réconcilier les dépôts sans rien perdre (à faire en premier, une
seule session).**

1. Sur memscan, relever `git status`, mettre de côté les fichiers Saturn sans
   rapport, puis commiter les travaux GBA V28–V35 par chemins explicites avec
   signature (y compris `src/mach/gba_video/`, `tools/gba_profile/`,
   `tests/gba_video_choice.py` et les docs GBA). Ne pas commiter les sorties
   locales ni les ROMs.
2. `git fetch`, rebaser `master` sur `origin/master` (ou fusionner sans perte) :
   récupérer les commits GP32 58–59 et les fixtures d'`origin/master`, garder
   les commits Saturn locaux et les docs GBA, résoudre les doublons déjà
   identiques (`ws_machine.c`, `tools/gp32_profile/replay.c`,
   `test_direct.py`).
3. Dans m0boy, mettre `main` à jour sur `origin/main` (`e217a24e` ou plus
   récent) sans toucher aux ROMs hors dépôt ; vérifier que les fichiers
   GBA/GP32 y sont propres.
4. Rebaser les patches GBA V1–V32 sur `origin/main` (qui contient déjà V1–V5
   amont) et replier le runtime GBA dans m0boy plutôt que de le garder
   dupliqué dans `src/mach/gba_video/` ; sinon resynchroniser la copie
   vendoriée et pointer `gba_regs_parity` sur le fichier réellement compilé.
5. Reconstruire et rejouer les contrôles ci-dessus avec les révisions
   synchronisées, puis les fixtures `origin/master` de `tools/gp32_profile`
   (`test_waits.py` à cache line/arrondi, `test_direct.py` capture PPM) et
   `test_gba_waits.py` avec un `m0recomp` reconstruit. Consigner révisions,
   commandes, résultats et écarts dans les journaux et mettre à jour cette
   section avant de s'arrêter.

**Étape B — étape 3 du portage ARM (prochain jalon de code).** Retirer le
comptage des cycles sur les chemins prouvés, pour GP32 et GBA, sans casser le
modèle fidèle (`M0_ARM_PORT_CLOCK` reste le témoin de regroupement). Prouver
les lectures temporelles, IRQ, DMA, observateurs et réécritures de code ;
valider sur j58 (601–606), j59 (1800–2200) et la fixture GBA `test_gba_waits`
avec images, son, sauvegardes, dates/IRQ et zéro repli ; publier les mesures
avant/après et les limites restantes.

**Étapes suivantes, dans l'ordre du plan de portage** : lectures temporelles
et doubles lectures natives (les sites `paired` ne sont pas encore sautés en
natif GP32 ; la synchronisation VBlank/HBlank par défaut reste à faire) ;
étape 4 (propagation des adresses constantes, périphériques et DMA directs) ;
étape 5 (fonctions C, registres locaux, appels directs et aiguilleur résiduel) ;
étape 6 (portage complet validé sur deux parcours GP32/GBA et d'autres jeux).
Le chantier vidéo GBA V1–V35 est clos pour le périmètre actuel ; restent en
backlog non bloquant le filtre V23 expérimental, le mode HD affine, la capture
GPU multi-travailleurs et les mesures de coût ARM restantes.

### Rituel de mise à jour

1. Au début : lire ce contexte, comparer les révisions locales aux références
   distantes, vérifier l'absence de travail non commité à préserver, puis lancer
   les contrôles ciblés.
2. Traiter une seule étape par session ; ne pas élargir le périmètre pendant
   une compaction.
3. En fin d'étape : consigner date, révisions exactes, commandes, entrées,
   résultats, premier écart et limites dans le journal concerné (`JOURNAL.fr.md`
   pour GBA/GP32 ou `ARMv4T.fr.md` pour le cœur et le portage), cocher seulement
   les jalons démontrés avec lien vers la preuve, puis réécrire cette section
   (état, prochaine action vérifiable).
4. Commiter par chemins explicites avec signature (`Co-Authored-By: ...`),
   synchroniser `memscan/master` et `m0boy/main` avec `git pull --rebase` avant
   de pousser, puis s'arrêter pour permettre le clear.

---

**GP32 — démarrage direct obligatoire.** Charger le jeu en HLE, sans yAnl,
sans navigation dans un lanceur et sans état hérité d’un firmware.
Les anciens parcours et leurs chiffres sont archivés. Suivre le
[protocole direct](ARMv4T.fr.md#jalon-56) pour toute nouvelle mesure.

## Reprise du 27 décembre 2026

Travailler sur `memscan/master` et `m0boy/main`. Synchroniser les deux dépôts
avec `git pull --rebase` avant de pousser. Claude travaille aussi sur ces branches.
Lire les [méthodes de portage](../../RECOMPILATION-PORTAGE.fr.md), le
[modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) et le
[journal du jalon 57](ARMv4T.fr.md#jalon-57).

**Consigne du propriétaire, prioritaire sur les anciennes consignes de poursuite**
— traiter une seule étape par session. À la fin de chaque étape, mettre à jour
ce plan et le journal ARMv4T, consigner les commandes, les résultats et les
écarts, commiter par chemins explicites avec signature, synchroniser, pousser
puis **s’arrêter**. Après un clear ou une compaction, repartir de ce dossier.
La compaction en cours d’étape ne change pas le périmètre.

### Ordre de reprise ARM

0. [x] Partager le départ de campagne GBA et GP32 entre processus
   (deepeel `291aa63c`). Pour un essai de campagne, relever la publication
   de `start.state` et le lancement d’un enfant aléatoire avec `--from-state`.
1. [x] Produire dans les projets AOT la liste des branches arrière directes.
   Introduire l’attente événementielle optionnelle sur les formes invariantes
   déjà reconnues. Garder la compilation fidèle par défaut. Voir le jalon 54.
2. [x] Analyser les attentes restantes. Croiser
   `ARM_WAIT` avec les fréquences et les adresses de lecture observées.
   Séparer les boucles de calcul, les temporisations et les lectures répétées
   sans effet de bord. Contrôler le son, les sauvegardes et les images par trame GP32. Vérifier
   les boucles Thumb GP32, ARM GBA et le code en RAM. Ajouter une fixture
   par forme, y compris modification du code et IRQ au bord de l’événement.
   Publier le nombre de sites effectivement pris et les replis par motif.
   Voir le jalon 55. Les deux départs GP32 sont archivés.
3. [ ] **Étape du portage** — retirer le comptage des cycles du
   code traduit sur les chemins prouvés. Le [jalon 57](ARMv4T.fr.md#jalon-57)
   regroupe les décomptes du modèle fidèle et conserve le coût de chaque tour.
   Même activée, l’option `M0_ARM_PORT_CLOCK` laisse cette étape ouverte.
   - [x] [Jalon 58](ARMv4T.fr.md#jalon-58) : les attentes ARM simples
     invariantes GP32 rendent la main à l’ordonnanceur sans décaler la phase
     de boucle ni traverser un événement ; une boucle à cheval sur deux lignes
     de cache est reconnue. Le rejeu direct 601–606 concorde (VBlank, images,
     son, EEPROM, SDRAM).
   - [x] [Jalon 59](ARMv4T.fr.md#jalon-59) : parcours HLE direct
     [pinball-hle.txt](pinball-hle.txt) jusqu’à la table « IGNITION » et
     « launch again ». La comparaison 1800–2200 concorde sur 400 VBlank, les
     images, 173 719 couples stéréo, l’EEPROM et la SDRAM ; le DMA audio relit
     la mémoire à son échéance par défaut. Restent les doubles lectures
     natives, les autres lectures temporelles, la synchronisation HBlank et
     la GBA.
   - Faire avancer le temps aux attentes explicites et aux lectures temporelles.
     Vérifier les IRQ aux attentes et aux retours de boucle. Synchroniser au
     VBlank par défaut et au HBlank pour les effets par ligne.
   - Garder le chemin fidèle pour les délais logiciels. Tester les boucles
     sans événement et les modifications du code en RAM.
   - Vérifier dans le C généré que les chemins portés ne débitent plus de
     cycles. Comparer images aux mêmes trames de jeu, son et sauvegardes
     avec le mode fidèle. Pour la GP32, établir un parcours de jeu HLE
     direct qui exécute effectivement les sites concernés.
4. [ ] Propager les adresses constantes et appeler les périphériques
   directement. Vérifier largeur, alignement, miroirs et effets de lecture.
   Traiter les DMA immédiats et différés, leur fin et les IRQ, avec retour
   au bus fidèle pour les cas dynamiques.
5. [ ] Former des fonctions depuis les entrées, appels et retours prouvés.
   Garder les registres en variables locales et les matérialiser aux sorties.
   Émettre des appels C directs avec gardes du code modifiable. Garder
   l’aiguilleur pour les destinations inconnues et réinjecter les manques.
6. [ ] Valider le portage complet sur les deux parcours et d’autres jeux.
   Comparer les images par trame, le son, les sauvegardes, les IRQ, les
   replis et le coût hôte. Reprendre le chantier vidéo GBA séparé ci-dessous.
   Aucun second CPU de jeu à synchroniser dans ces deux cœurs ARM.

À chaque étape garder le cœur ARMv4T commun original et ses tests. Conserver
les ROMs hors dépôt. Les parcours réels mesurent l’outil sur l’hôte. Vérifier
les références avant de réutiliser un ancien correctif.

### Restes après la reprise du 27 décembre 2026

Les jalons 58 et 59 sont commités dans m0boy et memscan. Les éléments du plan
qui restent ouverts le sont pour les raisons suivantes :

- **Étape 3, retirer le comptage des cycles sur les chemins prouvés** : le
  générateur débite encore le budget ou `g->now` sur chaque instruction ;
  `M0_ARM_PORT_CLOCK` ne fait que regrouper des tours. Supprimer ces débits
  demande un nouveau mode d’émission et la preuve que toutes les lectures
  temporelles, IRQ et observateurs restent exacts, ce qui n’est pas couvert
  par les jalons 57–59. C’est le prochain jalon de code.
- **Doubles lectures natives et autres lectures temporelles** : `paired_poll`
  existe pour le modèle fidèle et événementiel, mais le saut natif
  `M0_GP32_NATIVE_WAIT` ne traite que les boucles simples stables ; l’extrait
  1800–2200 n’exécute aucun site `paired`. Les temporisateurs et autres
  registres temporels sans lecture LCD gardent le chemin fidèle.
- **Synchronisation VBlank/HBlank par défaut** : l’hôte reçoit toujours une
  trame au VBlank, mais le portage ne pilote pas encore les effets par ligne
  à chaque HBlank ; `M0_GP32_NATIVE_WAIT` reste donc une option.
- **Étapes 4 et 5 (périphériques directs, fonctions C)** : aucune propagation
  inter-instructions des adresses constantes, ni abaissement direct des DMA,
  ni formation de fonctions avec registres locaux n’existe dans les
  émetteurs ARM. Ce sont des jalons distincts à concevoir à partir du modèle
  de portage, pas des correctifs locaux des attentes.
- **Étape 6 et autres jeux** : seul `PinballDreams.fxe` est présent dans le
  dossier hors dépôt ; Her Knights ou un second jeu réel ne sont pas
  disponibles ici pour la validation demandée.
- **GBA** : les fixtures `test_gba_waits.py` et `test_gba_native.py` passent ;
  le mode `--no-pixels 1` a été ajouté (origines affines extraites et
  conservées, dates/état/son inchangés) pour le profil. Le plan Vulkan GBA
  demande d’abord des mesures sur les cartouches commerciales listées dans
  `GBA-VIDEO.fr.md`, absentes de `m0boy/roms/gba` dans ce dossier ; le profil
  réel, les captures par ligne et les shaders ne peuvent pas être validés ni
  mesurés sans elles. La réduction ARM restante sur GBA exige aussi ces
  parcours longs.
- **Point au propriétaire** : le choix du parcours et des observateurs pour
  le nombre d’instructions hôte par instruction ARM reste ouvert ; il est
  désormais possible sur le parcours direct du jalon 59, mais aucune consigne
  écrite ne fixe encore ce protocole.

**Repères antérieurs** — lire d’abord [Priorité — une véritable recompilation native](#priorité--une-véritable-recompilation-native),
puis le [bilan des séquences natives](ARMv4T.fr.md#jalon-53-en-cours--séquences-natives-et-échéances-matérielles). Ces consignes remplacent les anciennes listes de reprise.

Écrit le 23 décembre 2026 par Claude à la demande du propriétaire, après lecture du
[journal ARMv4T](ARMv4T.fr.md) (jalons 1 à 38) et du code publié. Ce fichier donne l'**ordre
de travail** ; le journal garde les preuves. L'agent qui avance coche ici et consigne là-bas.
Un point qui se révèle faux se corrige ici, avec la mesure qui le montre.

## Reprise vidéo et performances ARM — 26 décembre 2026

- [x] Doubles attentes GP32, cache des écritures, préchargement groupé GBA
  et réduction des passes du PPU logiciel (m0boy `0a3b054`).
- [ ] Suivre le [plan GBA Vulkan](../gba/PLAN-GBA-VULKAN.fr.md) en commençant par
  le profil AOT et la séparation des événements LCD du calcul des pixels.
- [ ] [Réduire le coût ARM restant](../gba/PLAN-GBA-VULKAN.fr.md#réduction-restante-hors-vidéo)
  sur les deux plateformes et refaire les mesures du journal.

## But et mesure

Une vraie recompilation : le binaire exécute du C issu du programme, sans décoder ni appeler
un pas générique par instruction. Chaque étape de l'AOT publie trois nombres, sur un parcours
fixe (Pinball Dreams, nouveau parcours HLE à établir au-delà du démarrage) :

- instructions hôte par instruction ARM émulée (`perf stat -e instructions:u`) ;
- part des instructions exécutées hors du C spécialisé (repli et gestionnaires génériques) ;
- état final (registres, CPSR, SDRAM, image) identique à celui du cœur commun.

Sans ces nombres, « spécialisé » ne dit rien du gain.

## Priorité — une véritable recompilation native

**Consigne du propriétaire, 26 décembre 2026, après le jalon 52.**

> la priorité est une véritable recompilation native => comme si les auteurs
> originaux avaient porté le jeu depuis les sources ;
> le nombre d'instructions x86 par instruction ARM DOIT être minimal ;
> il ne doit PAS y avoir de repli => du repli, c'est de la couverture découverte
> et à recompiler.

Lecture de l’agent, à corriger ici si elle trahit la consigne :

- Un pas au cœur commun n’est pas un état stable : c’est du code qui vient
  d’être découvert, il est enregistré puis compilé. Rejouer une couverture
  déjà connue ne doit laisser aucun pas interprété.
- Toute l’ISA exécutée doit être émise, pas seulement l’ALU et les branches.
  Les jalons 51 et 52 (une fonction par instruction, appel par pointeur,
  seuil de 64 visites, instructions laissées au cœur, table qui sature) sont
  une étape, pas la cible : [mesure du jalon 52](ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine).
- La mesure reste celle du [But et mesure](#but-et-mesure). Le modèle est la
  région en C du jalon 45 : registres en variables locales, sauts internes
  en `goto`, 58,84 instructions hôte par pas sur GP32.
- Le natif garde ce que le noyau doit observer (les deux issues des
  conditions, IRQ, DMA, événements, accès, copies, budgets : cahier des
  charges du jalon 50). Un bloc s’arrête là où le noyau doit regarder, aux
  événements et aux points de fourche, pas à chaque instruction.
- Point à préciser avec le propriétaire : sur quel parcours se lit le nombre
  d’instructions hôte par instruction ARM dans deepeel, observateurs du noyau
  activés ou non.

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
`docs/platform/gp32/ARMv4T.fr.md` de m0boy. Limite connue : les films TAS essayés se désynchronisent avant la fin.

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

1. [x] [Mesure du PPU et estimation Vulkan HD](../gba/GBA-VIDEO.fr.md).
   Garder le logiciel comme référence. Le rendu HD reste à prototyper.
2. [x] Éliminer le redécodage de MRS/MSR, SWI et MCR/MRC, vérifier les deux cibles.
3. [x] Ventiler les replis restants par PC et par cause avant de les traiter.

## Reprise après pause du 26 décembre 2026

Lire les jalons 46 à 48 du [journal](ARMv4T.fr.md). Consigne du propriétaire :
chaque pas interprété indique de la couverture à recompiler. Documenter et
commiter chaque avancée. Pour les arrêts, appliquer la consigne du 27 décembre en tête du plan.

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
16 384 sites saturée. La couverture reste prioritaire sur le temps. Ce
mécanisme est une étape : voir la [priorité](#priorité--une-véritable-recompilation-native).

- [x] Collecte commune aux clones, émission asynchrone des opérations ALU
  ARM et Thumb admissibles, publication et enrichissement en cours de parcours.
- [x] Comparaison sur fixture avec réécriture en RAM, deux travailleurs et
  reprise dans un autre processus.
- [x] Branches ARM (`B`, `BL`, `BX`) et Thumb (`B`, `Bcc`, `BL`, `BX`),
  changements de mode et remplissage du pipeline ; campagnes avec fourches
  et IRQ comparées au témoin.
- [ ] Jalon 53 — tout émettre : accès mémoire `LDR`/`STR` ARM et Thumb par
  l'émetteur commun, puis le reste de l'ISA exécutée (décalages, registres
  hauts, `PUSH`/`POP`, `LDM`/`STM`, produits, `MRS`/`MSR`, `SWI`), avec les
  observateurs, les cycles, le DMA et la détection des copies ROM→RAM du
  runtime. Aucune instruction laissée au cœur.
- [ ] Jalon 54 — zéro repli, coût minimal : un pas au cœur commun est une
  découverte, enregistrée puis compilée ; table des sites sans saturation ;
  blocs avec sorties aux événements et aux points de fourche, registres en
  variables locales ; instructions hôte par instruction ARM mesurées sur
  ROM réelle, compilation comprise, avec et sans natif.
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

## Reprise après le jalon 52

> Archive du point de départ. Le [journal du jalon 53](ARMv4T.fr.md#jalon-53-en-cours--séquences-natives-et-échéances-matérielles) décrit les deux émetteurs actuels et les mesures.

Écrit à la pause du 26 décembre 2026, avant le jalon 53. Le jalon 52 est
commité (`9bae3ed0`, branche `desync-lib`, non poussé) ; m0boy est inchangé
(`96d8e68`). Lire d'abord la [priorité](#priorité--une-véritable-recompilation-native),
puis le [jalon 52](ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine).

**État du code.** `Operation::decode` dans `src/mach/gba_native.cpp` accepte
l'ALU sans décalage par registre et les branches, émises par `LocalAlu` et
`handler` de m0boy ; `native_step` dans `src/mach/gba_machine.c` les appelle
(cache de 256 entrées par machine, puis table commune de 16 384 sites).
`GbaOp` rend un entier, non nul quand le bus remplit le pipeline. Le test
est `gba_live_native` (`tests/gba_native.py`, fixture `fix_gba_native.gba`).
Des fichiers non suivis d'autres sessions traînent à la racine et dans
`docs/platform/saturn/` : ne pas y toucher.

**Le jalon 53 n'a commencé que par la lecture** de
`m0boy/recompiler/src/system/gba_aot.cpp`, qui donne le modèle à suivre :

- `shape()` classe chaque instruction : condition, cycles internes
  (`internal`, expression C évaluée avant le corps), `dynamic` (quitte vers
  r15 : `gba_refill`), `generic` (formes imprévisibles et exceptions),
  `fixed` (branchement direct).
- Une instruction s'émet : `handler(thumb, opcode, "gba_", "A4_NEXT")`, puis
  `gba_idle(g, pc, internal)`, puis `gba_refill(g)` si `dynamic`.
- Le `handler` nomme `gba_cpu_bus`, `gba_full_bus`, `gba_exit`, `gba_alu`,
  `gba_nz`, `gba_swi`, `gba_arm`, `gba_thumb`, `gba_thumb_word`,
  `gba_arm_memory`, `gba_thumb_memory`, `gba_coprocessor`. L'AOT les tient de
  `m0boy/targets/gba/runtime/gba_aot_code.h`, lié au runtime entier. Le
  module temporaire n'a que les en-têtes ARMv4T : il doit appeler le runtime
  de l'hôte, en une seule copie (cycles, périphériques, observateurs
  `trace` et `trace_dma` posés par `bind()`). Point de conception ouvert à
  la pause : fonctions exportées par l'hôte, ou table de pointeurs passée
  au chargement.

**Appris hors code, à ne pas redécouvrir :**

- Construire : `cmake --build build --parallel 4 --target deepeel fixtures`
  (binaire `build/deepeel`, fixtures dans `build/tests/`). Tests :
  `ctest --test-dir build -R 'gba|gp32|arm_isa'` (six tests, 23 s).
- `--code` et `--ram-profile` s'écrivent relativement au répertoire
  courant : lancer depuis un dossier vide, jamais depuis la racine.
- `--input` est retiré en ligne de commande. Un film se rejoue par
  `--tas 6214M` : la base TASVideos locale résout BizHawk 2.9.1 et
  télécharge le film. Réglages du jalon 50 : `GBA_MGBA_PREFETCH=1
  GBA_EEPROM_CYCLES=115000`.
- La parité se compare à un travailleur (`--jobs 1 --random 0`). À deux, le
  témoin sans natif n'est pas reproductible.
- `/usr/bin/time` est absent : `time` interne de bash. La machine est
  partagée avec d'autres sessions (liaisons LTO) : comparer par paires
  alternées et le dire.
- `/tmp/j52/` : `parity.sh`, `timing.sh`, et `emit_check.cpp`, le contrôle
  exhaustif de l'émission (il inclut `gba_native.cpp` pour atteindre
  `Operation`, compile par lots de 2 048 avec `/usr/sbin/cc -O2 -shared
  -fPIC -I m0boy/targets/common/runtime` ; 11 min pour 125 392 opérations).
  `/tmp` peut disparaître : en faire un test du dépôt au jalon 53.
- Les ROMs (Minish Cap Japon, Zelda, Super Mario Advance 2) et le BIOS sont
  dans `m0boy/roms/gba/`, hors dépôt.

Prochaine étape : le jalon 53, selon la priorité ci-dessus.
