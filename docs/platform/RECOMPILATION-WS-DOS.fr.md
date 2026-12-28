# Recompilation WonderSwan et DOS

Contexte permanent entre deepeel et m0boy. Audit du 28 décembre 2026 sur
deepeel `8ede6f2e` et m0boy `a801a6f2` (répertoire voisin `../m0boy`).
À chaque reprise, actualiser les révisions, la dernière preuve et la prochaine
action. L'ordre proposé ici est interne au chantier WS/DOS.

## Décision de départ

Consolider WonderSwan en premier. Le meilleur point de départ pour DOS réel
est le chemin 16 bits déjà exercé sur WS. DOS LE sert de témoin de régression
32 bits dès le premier changement partagé. Les trois parcours ont des
contrats de mémoire et de temps différents.

| Parcours | Exécution et couverture dans deepeel | Production de code dans m0boy |
|---|---|---|
| WS et WSC | `src/mach/ws_machine.c`, ISA statique `src/cpu/v30mz/`, adresse segmentée sur 20 bits puis résolution du mapper vers la cartouche | `src/profiles/ws.c` déclare `native_system = "ws"`. Régions C fidèles par défaut, oracle `--interp`, portage partiel `--ws-port`. |
| DOS réel MZ/COM | `src/mach/dos_machine.c` inclut `ws_cpu.c` sous le nom `dos_step`, réemploie le flot V30MZ et intercepte les services INT. PSP, image relogée, offsets du fichier d'origine. | `src/deepeel_cli.c`, fonction `build_recompiled`, publie directement `dos_native_host` et le programme. L'hôte interprète les instructions. |
| DOS LE/DPMI plat | `deepeel dos explore-hle`, objets LE chargés et relogés, clôture statique, CPU `DosX86` | `m0recomp --system dos --target desktop --coverage …` traduit déjà des régions x86 en C. Cette commande distincte n'est pas appelée par la branche DOS de publication ci-dessus. |

Le commentaire « DOS has no recompiler » de `CMakeLists.txt` décrit seulement
la publication de l'hôte. Le test `dos_native_chain` vérifie sa terminaison en
six pas. Il ne prouve aucune traduction. Le partage de `ws_cpu.c` décrit
l'oracle actuel du mode réel et ne garantit pas la compatibilité de toutes
les instructions NEC et Intel.

### Où intervenir

Dans m0boy, partir de `recompiler/src/cpu/x86/decoder.cpp` et des couples
`generator.cpp` et `emitter.cpp` sous `recompiler/src/system/{wonderswan,dos}/`.
Le décodage de traduction est partagé. Le décodeur de flot de deepeel reste
à contrôler séparément. La couverture v1 donne les têtes via `kStart`
(`each_cov_head`). Conserver l'index compact `bank * 0x4000 + (addr & 0x3fff)`.
Une tête identifie une source de code, sans garantir les octets présents
à l'exécution après commutation de banque, relogement ou écriture.

- WS fidèle conserve le SoC, les budgets jusqu'au prochain événement et le
  prologue IRQ dans `targets/wonderswan/runtime/ws_cpu.c`. Les observateurs
  peuvent désactiver le natif. Vérifier la prise des régions hors traçage.
- WS port avance aux attentes reconnues, spécialise certains ports constants
  et sépare des entrées de fonctions. Une image identique sur la fixture
  ne valide ni le son ni la livraison des IRQ sur un jeu complet.
- LE possède ses propres aides dans `targets/dos/runtime/dos_gen.h`,
  ses ticks et ses services. Les tests de boucle tolèrent encore des replis
  DOS pour les octets CD, EE et 8E. Mesurer les occurrences dynamiques
  avant de choisir les formes suivantes.

Lire les [contrats de couverture](../COUVERTURE.fr.md), les fiches
[WS](ws/COUVERTURE.fr.md) et [DOS](dos/COUVERTURE.fr.md), puis dans m0boy
`docs/platform/{ws,dos}/RECOMPILATION.fr.md`. Conserver la
[machine fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) comme oracle du
[portage natif](../RECOMPILATION-PORTAGE.fr.md). Garder la fenêtre commune
pour tous les modes interactifs.

## Plan et critères de sortie

1. **Établir la preuve WS de bout en bout.** Étendre `tests/cov_loop.py`
   ou un test adjacent pour fournir la même couverture deepeel aux trois
   modes sur les fixtures mono et couleur. Aujourd'hui la boucle compare
   deux générations et `test_ws_e2e.py` alimente le port avec la couverture
   de l'interpréteur mono. Relever têtes, régions réellement entrées, pas
   interprétés par motif et attentes. Exiger RAM et empreintes identiques
   entre fidèle et interpréteur, puis image, audio et ordre des événements
   aux mêmes points de synchronisation pour le port. Refuser un succès
   obtenu intégralement par repli.
2. **Sécuriser le socle 16 bits.** Générer des cas préfixes, ModRM,
   dépassement IP, alias CS:IP, appels proches et lointains, REP interrompu
   et changements de banque entre deux entrées. Modifier aussi un immédiat
   sans toucher l'opcode. Comparer longueur, flot et destination entre
   analyse, traduction et exécution. Exiger une sortie avant tout effet
   obsolète. Factoriser les opérations validées et isoler les différences
   NEC, les accès mémoire, les interruptions et l'horloge par profil.
3. **Achever progressivement le port WS.** Prioriser les replis chauds du
   relevé de l'étape 1. Former des fonctions C avec registres locaux et
   appels directs prouvés, matérialiser l'état aux sorties indirectes.
   Tester réveil HLT, timers, VBlank, DMA et reprise d'état en pleine
   attente. Accepter chaque lot sur les deux modèles WS avec les contrôles
   de l'étape 1 et publier séparément le coût hôte à travail égal.
4. **Ajouter DOS réel fidèle.** Réutiliser le chargeur et les services du
   pont. Établir la correspondance fichier → image relogée → CS:IP avant
   émission. Garder les octets relogés attendus, sortir sur code modifié
   ou inconnu, revenir au pont pour INT. Tester COM, MZ avec relogement,
   retour lointain et auto-modification. Exiger des régions prises et
   comparer CPU, mémoire, sorties et motif d'arrêt à l'hôte actuel.
5. **Unifier la publication DOS.** Détecter LE par validation de l'image
   avant de retenir MZ, y compris avec un stub DOS. Tester les trois formats
   via la commande utilisateur, conserver l'oracle sélectionnable et annoncer
   explicitement le mode obtenu. Vérifier pour chacun la réinjection de
   `M0_COVERAGE` et les empreintes après régénération. Puis porter les
   fonctions DOS chaudes en synchronisant aux services, attentes et événements
   d'horloge, avec les mêmes contrôles de sorties que le fidèle.

Toute divergence passe par `deepeel desync` contre référence. Vérifier dès
l'étape 1 que le pilote capture le binaire généré dans le mode demandé.
Ajouter le branchement ou le domaine manquant avant le diagnostic. En DOS
réel l'unité DSY est l'instruction, REP comprise en une unité. Ne pas
transposer ce découpage aux trames WS. Toute analyse manuelle impose de
généraliser le diagnostic dans desync, de le tester sur la capture et de
le commiter. Les fixtures restent dans le build ou un répertoire temporaire.

## Manques relevés à la relecture (28 décembre 2026)

Lecture de code sur m0boy `a801a6f2`, sans essai.

| Manque | Constat | À faire, et à quelle étape |
|---|---|---|
| **Aucun natif en campagne** | `ws.c` et les profils DOS de deepeel ne posent pas `.scout`. La règle du propriétaire demande un natif dès que possible. | Étape **1bis** pour WS, puis à la fin de l'étape 4 pour DOS : export des replis réinjecté, empreintes égales à l'instrumenté avant de créditer un apport. |
| Mesure de départ | L'étape 3 parle de « coût hôte » sans référence. Elles existent : `bench_ws` 44,44 et `bench_dos` (LE) 19,29 instructions hôte par instruction invitée. Le portage WS et le DOS réel n'en ont pas. | Les relever à l'étape 1, les reporter à chaque lot ; ajouter un banc portage et un banc MZ/COM. |
| **Fenêtre DOS à part** | `targets/dos/host/dos_host.c` crée sa propre fenêtre SDL sans `pc_frontend.h`. La règle demande une seule fenêtre pour tous les modes. | Étape 5 : passer par le module commun, puis échelle, filtres, plein écran, manettes, états et rejeu comme partout. |
| **Programmes DOS compactés** | LZEXE, PKLITE ou EXEPACK décompressent en RAM : le code exécuté n'est pas dans le fichier. « Sortir sur code inconnu » laisserait ces jeux entièrement interprétés. Aucun traitement n'est prévu. | À l'étape 4 : code en RAM gardé par ses octets, comme les variantes RAM du Z80 ; fixture qui se décompresse puis s'exécute. |
| Périphériques DOS | Aucune carte son n'apparaît dans le runtime ; EMS et XMS non plus. Interruptions matérielles détournées par le programme (timer, clavier) non citées. | À l'étape 4 : recenser ce qu'exigent les jeux visés, écrire ce qui reste dehors ; tester des gestionnaires `INT 8` et `INT 9` installés par le programme. |
| Déterminisme WS | Un `state_hash` non reproductible a été soupçonné sur `wonderswan_end_to_end`. Non revérifié ici. | À l'étape 1 : relancer le test en série (cent fois) avant de s'appuyer sur les empreintes ; corriger avec `deepeel desync` s'il diverge. |
| Aléatoire | `wonderswan_random` et `dos_random` existent. L'étape 2 ne dit pas de s'y appuyer. | Étendre ces deux tests aux cas listés (préfixes, alias CS:IP, REP interrompu, banques), sans en créer de parallèles. |
| Films TAS | Aucune étape ne rejoue un film. | À l'étape 3 : un film WS de référence en fidèle et en port, sans adaptation, métadonnées par l'API TASVideos. Pour DOS, vérifier ce que deepeel sait rejouer et l'écrire. |
| Vidéo | WS a un backend Vulkan (`wonderswan_vulkan`), DOS n'en a pas. | Garder le test WS vert ; pour DOS, qui dessine au CPU, afficher le tampon par le shader commun à l'étape 5. |
| Conventions | Les six points de [CONVENTIONS-PLATEFORMES](../CONVENTIONS-PLATEFORMES.fr.md) ne sont pas repris pour le DOS réel ni pour le port WS. | Chaque lot nomme son test pour (a), (b), (c) et (e), ou justifie. |

## Reproduction et journal

Depuis deepeel avec un build configuré sur le même arbre m0boy que les
sources du runtime, reconstruire le générateur avant les essais.

```sh
cmake --build build --target deepeel m0recomp -j1
ctest --test-dir build --output-on-failure -R '^(ws_bridge|ws_regs_parity|core_dos|dos_native_chain|cov_loop_ws|cov_loop_dos)$'
python3 ../m0boy/tests/test_ws_e2e.py "$PWD/build/bin/m0recomp"
python3 ../m0boy/tests/test_dos_e2e.py "$PWD/build/bin/m0recomp"
```

### Point de reprise du 28 décembre 2026

Les six CTest ciblés ont réussi sur fixtures, dont cinq au premier passage.
`cov_loop_dos` échouait à la compilation autour de `dos_gen_after`, puis
a réussi après reconstruction de la seule cible `m0recomp`. Écarter le
binaire local `../m0boy/build-ws/bin/m0recomp` qui ignore le système DOS
et échoue au contrôle des ports constants WS. Avec `build/bin/m0recomp`
reconstruit, les deux tests m0boy passent (WS mono et couleur, fenêtre PC,
DOS LE 38 instructions traduites et 49 lignes de couverture). Aucun jeu
réel testé. Prochaine action, étape 1, commencer par ajouter la variante
couleur au contrôle du port avec couverture issue de deepeel.
