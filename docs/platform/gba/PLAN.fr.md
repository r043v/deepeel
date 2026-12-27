# GBA — cœur ARM7TDMI, recompilation et rendu Vulkan

## Reprise du 27 décembre 2026 — audit et contexte permanent

**Contexte permanent commun à lire en premier :**
[Contexte permanent GBA/GP32](../gp32/PLAN.fr.md#contexte-permanent). Il
décrit les dépôts divergents, les travaux V28–V35 non commités, l’état
vérifié de GP32 j58–j59 dans la référence et les prochaines actions.

**État local vérifié le 27 décembre 2026 (après étape 6).** V28 à V35
sont commitées (`a0a457ff`) avec les patches `tools/gba_profile/`, la fixture
`fix_gba_video.gba` et le test `gba_video_choice` ; le runtime GBA, la capture
et le backend Vulkan sont dans m0boy (`59752549`, `699d0433`) et `src/mach/gba_video/`
a été supprimé (`f82b56de`). `memscan` a fusionné `origin/master` (`cf1dd374`)
et m0boy `main` est à jour sur `origin/main` (`c4716c7e`) plus les patches GBA.
Le `build/` local a `BUILD_GBA_VULKAN=ON` ; `gba_video_choice` passe (zéro
écart soft/Vulkan/compare) avec les tests GBA/GP32/ARM (10 sur 10 avec
`core_outputs`), `gba_regs_parity` lit désormais le vrai `gba_bus.c` de m0boy,
et les 11 tests GBA m0boy passent. Le mode port `M0_ARM_PORT` (`--gba-port`,
m0boy `3becc9b7`) retire le comptage de cycles du C généré, fait avancer les
attentes Thumb et ARM invariantes au prochain événement (`gba_port_wait`) et
exécute les boucles itérées Thumb/ARM en C sans fetch (`gba_port_sample`,
soupape globale `gba_port_backedge`). L’étape 4 (`197205c1`) propage les
constantes inter-instructions (littéraux PC compris) et appelle directement
EWRAM/IWRAM, les registres IO (DMA compris) et palette/VRAM/OAM par
`gba_fixed_access` avec gardes et repli sur le bus fidèle ; `gba_fixed` et
`test_gba_waits.py` valident largeurs, alignement, miroirs, effets de lecture,
DMA HBlank/VBlank et les sorties portées (images et son identiques au fidèle,
état/pas différents). L’étape 5 (`c7896789`, tests `780982d2`) forme les
fonctions feuilles ARM/Thumb en fonctions C à registres locaux, avec appels C
directs gardés par les mots de code (RAM/ROM) et repli sur l’aiguilleur
résiduel ; les fixtures GBA `func`, `tfunc` et `guard` comparent les IWRAM
fidèle/port et le cas de code modifié. Limites restantes : capture GPU
mono-machine (`--jobs 1`), attentes en RAM restant sur le chemin traduit
ordinaire, synchronisation HBlank/VBlank par le prochain événement matériel
(pas d’ordonnanceur de ligne dédié), accès directs limités aux transferts
simples alignés en mode port, fonctions formées feuilles et acycliques seulement.

Décision V35 : garder SDL/`soft` par défaut et Vulkan explicite ; filtre V23
expérimental, cache de tuiles rejeté, listes actives/SIMD sous macro.
L’étape 6 a validé les fixtures ARM/Thumb/DMA et la fixture vidéo en mode
port (`gba_video_choice`: `ok`, son identique, trame 1 à 33 octets près et
trames 2–24 identiques), mesuré le coût hôte (`243 234 483` instructions
fidèle contre `153 176 591` port sur 24 trames) et consigné les limites dans
le [contexte permanent](../gp32/PLAN.fr.md#contexte-permanent). Prochaine
action : réduire le coût ARM restant et étendre la validation GBA (sauvegardes
persistantes, autres jeux) ; backlog vidéo V23/HD/capture GPU inchangé.

Sur l’export M1, M0_ARM_PORT_CLOCK ne sélectionne pas le regroupement.
M0_ARM_EVENT_WAIT modifie le décompte des pas. Voir A4 pour les témoins.

M1 a comparé interpréteur et AOT sur m0boy `ded449c5` extrait de la référence
locale `origin/main`. Les 22 670 535 pas concordent sans repli AOT.
Les répertoires de travail memscan `fc81ea15` et m0boy `b4c4baf2` sont en
retard sur les références locales `origin/master` et `origin/main`.
Vérifier les révisions avant toute modification du runtime.

Le [plan ARM partagé](../gp32/PLAN.fr.md) fixe l’ordre des travaux communs.
Le [jalon 57](../gp32/ARMv4T.fr.md#jalon-57) groupe les coûts de cycles.
La référence memscan `dee7d967` documente aussi les jalons GP32 58 et 59,
dont la correction du décalage sur 601–606 et le parcours HLE 1800–2200.
Lire `git show dee7d967:docs/platform/gp32/PLAN.fr.md` si la copie locale
s’arrête au jalon 58. Ne pas transposer ces validations à la GBA.

## Où intervenir

Les chemins de m0boy sont relatifs au dépôt configuré par `M0BOY_DIR`.
Dans ce dépôt, le runtime GBA est dans `targets/gba/runtime/`.

| Sujet | Source à lire | Contrat à préserver |
|---|---|---|
| Exploration deepeel | memscan `src/mach/gba_machine.c`, `gba_native.cpp`, `gba_native_emit.cpp` | Fourches, observations, provenance ROM du code copié en RAM, invalidation des blocs réécrits |
| CPU et bus | m0boy `gba_bus.c`, `gba_bios.c`, `gba_run.c` du runtime | ARMv4T commun, profil ARM7TDMI, IRQ, réveil, pipeline, préchargement et ordre des événements |
| Génération AOT | m0boy `recompiler/src/system/gba_aot.cpp` et `recompiler/src/cpu/armv4t/` | Carte de couverture et image vers régions C ARM et Thumb, variantes du code en RAM |
| Exécution AOT | m0boy `gba_aot_code.h`, `gba_run.c` du runtime | Respecter les échéances et rendre la main au cœur lors d’une sortie de région qui l’exige |
| Vidéo | m0boy `gba_bus.c`, `gba_ppu.c`, `gba_play.c`, `gba_boot.c` du runtime | Distinguer évolution LCD, calcul BGR555, présentation et empreintes |
| Export PC | m0boy `recompiler/src/direct_build.cpp` et projet GBA généré | Vérifier les exports avec et sans Vulkan après régénération |

Note de provenance (27 décembre 2026) : après l’étape A, le runtime GBA, la
capture et le backend Vulkan sont dans m0boy `main` (`59752549`, `699d0433`)
et deepeel les compile directement depuis `../m0boy` ; `src/mach/gba_video/`
n’existe plus. Toute modification du runtime GBA se fait donc dans m0boy,
puis dans le patch historique `tools/gba_profile/` correspondant si besoin.

La compilation à la volée de deepeel accélère l’exploration. Pour changer le
programme PC produit par m0recomp, intervenir dans m0boy et régénérer le C.
Suivre le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) comme
oracle et le [modèle de portage](../../RECOMPILATION-PORTAGE.fr.md) comme cible.
Préserver la [couverture GBA](COUVERTURE.fr.md) et la [norme commune](../../COUVERTURE.fr.md).

## Mesure de départ

Observation historique sur 300 trames, 22 670 535 pas invités, aucun repli.
Les coûts concernent le parcours entier sur l’hôte de mesure.

| Variante | Instructions x86 par pas invité |
|---|---:|
| Départ | 83,57 |
| Séquences et préchargement groupés | 74,98 |
| PPU logiciel optimisé | 60,29 |

Le gain de 14,69 par pas entre les deux dernières variantes ne donne pas
le coût restant du PPU. Les [temps vidéo historiques](GBA-VIDEO.fr.md)
utilisent le CPU interprété. Éviter de combiner les deux séries.

- [x] **[M1](JOURNAL.fr.md#m1)** Retrouver dans le journal ARMv4T les commandes, les entrées et
  les options du parcours. Identifier les deux révisions, la carte de code,
  le BIOS ou HLE, le compilateur et la machine. Comparer pas, replis et empreintes.
- [x] **[M2](JOURNAL.fr.md#m2)** Mesurer le binaire normal avec `perf stat -e instructions:u`,
  attribuer les coûts par symbole et contrôler le surcoût des sondes sur
  une construction séparée. Distinguer fonds, objets, composition, conversion
  et hachage. Signaler les postes absents du parcours mesuré.

## Cœur et recompilation

- [x] **[A1](JOURNAL.fr.md#a1)** Classer les coûts dynamiques des accès mémoire, sorties de région,
  refus de regroupement et attentes. Distinguer sites émis et sites exécutés.
- [x] **[A2](JOURNAL.fr.md#a2)** Étendre les séquences prouvées sûres. Tester les échéances juste
  avant, pendant et après la séquence, les IRQ, DMA, changements de préchargement
  et réécritures du code en IWRAM et EWRAM. Vérifier les observateurs de couverture.
- [x] **[A3](JOURNAL.fr.md#a3)** Pour chaque attente candidate, prouver la stabilité de la lecture,
  les dépendances entre tours et les effets visibles. Faire avancer la machine
  jusqu’au premier événement pertinent sur les chemins validés. Garder le
  chemin fidèle sélectionnable. `M0_ARM_PORT_CLOCK` conserve le coût des tours.
- [x] **[A4](JOURNAL.fr.md#a4)** Comparer aux points de synchronisation PC, registres, drapeaux,
  mémoire, IRQ, DMA, image, audio et sauvegarde. Documenter le premier écart.
  Si le port supprime des tours, publier les pas évités et le coût par trame.
  Un parcours sans repli ne suffit pas pour conclure à la parité.

## LCD et Vulkan

**État amont à distinguer de la validation locale.** Dans m0boy
`ded449c5`, consulter `docs/platform/gba/VULKAN.fr.md`. La capture,
le shader `targets/gba/video/gba_ppu.comp` des modes 0 à 5 et l’option
`--video vulkan` existent déjà. SDL reste le défaut. Avant tout travail
vidéo, rapprocher V1 à V5 des tests amont et cocher les critères démontrés.
Les cases ouvertes indiquent les vérifications restantes dans ce suivi.
M1 n’a exécuté aucun test GPU.

Le [plan vidéo détaillé](PLAN-GBA-VULKAN.fr.md) porte les choix techniques,
les cas limites et les mesures de performance. Suivre ici les jalons validés.

- [x] **[V1](JOURNAL.fr.md#v1)** Extraire de `gba_draw_line` l’avancement des deux origines affines.
  À `LCD_HBLANK`, lire les origines courantes puis les avancer exactement
  une fois par ligne visible, même en blanc forcé. Préserver l’ordre du DMA
  et de l’IRQ HBlank. Tester l’état machine avec et sans calcul des pixels.
- [x] **[V2](JOURNAL.fr.md#v2)** Capturer les registres et versions de VRAM, OAM et palette par
  ligne. Couvrir les écritures CPU, DMA, BIOS HLE et AOT. Fermer chaque trame
  avant le DMA VBlank. Rejouer sur CPU avec égalité ligne par ligne, y compris
  lors de changements de palette à chaque HBlank.
- [x] **V3** Calculer hors écran le mode 3 sur GPU à partir des états capturés.
  Comparer les 38 400 couleurs BGR555 avant conversion. Signaler la première
  coordonnée divergente, la ligne, les registres et les versions utilisées.
- [x] **V4** Étendre aux modes 4 et 5, puis 0 à 2, objets, fenêtres et effets.
  Valider chaque ajout contre le logiciel à 1×. Tester le budget des objets,
  les égalités de priorité et la transparence.
- [x] **[V5](JOURNAL.fr.md#v5)** Intégrer les shaders aux exports PC. Viser une soumission par
  trame sans attente par ligne. Comparer logiciel, Vulkan hors écran et
  Vulkan présenté après chauffe, à entrées égales. Publier coût CPU, volume
  transféré, temps GPU, médiane et 95e centile de bout en bout. Garder le
  logiciel par défaut tant que les critères du plan vidéo restent ouverts.
- [x] **[V6](JOURNAL.fr.md#v6)** Évaluer le mode 3 affine à 2× hors écran après parité à 1×.
- [x] **[V7](JOURNAL.fr.md#v7)** Séparer composition et relecture par horodatage Vulkan à 1× et 2×.
- [x] **[V8](JOURNAL.fr.md#v8)** Mesurer les phases de la relecture côté hôte à 1× et 2×.
- [x] **[V9](JOURNAL.fr.md#v9)** Comparer le premier type compatible et la préférence HOST_CACHED.
- [x] **[V10](JOURNAL.fr.md#v10)** Mesurer la réutilisation du tampon et vérifier son redimensionnement.
- [x] **[V11](JOURNAL.fr.md#v11)** Comparer les p95 à 1× par paire et les phases des trames lentes.
- [x] [V12](JOURNAL.fr.md#v12) Comparer temps GPU et résidu de composition selon le rang des trames.
- [x] [V13](JOURNAL.fr.md#v13) Décomposer les écarts de p95 au rang 95 exact.
- [x] [V14](JOURNAL.fr.md#v14) Vérifier la sensibilité aux rangs 93 à 97.
- [x] [V15](JOURNAL.fr.md#v15) Scinder la mesure GPU avant le premier dispatch.
- [x] [V16](JOURNAL.fr.md#v16) Mesurer trois cadences d’écriture VRAM.
- [x] [V17](JOURNAL.fr.md#v17) Isoler le découpage à VRAM fixe.
- [x] [V18](JOURNAL.fr.md#v18) Apparier les trames V16 et V17 à découpage égal.
- [x] [V19](JOURNAL.fr.md#v19) Mesurer les barrières seules à VRAM fixe.
- [x] [V20](JOURNAL.fr.md#v20) Apparier V16 et V19 à barrières égales.
- [x] [V21](JOURNAL.fr.md#v21) Comparer les valeurs à copies identiques.
- [x] [V22](JOURNAL.fr.md#v22) Mesurer le filtrage des blocs VRAM inchangés.
- [x] [V23](JOURNAL.fr.md#v23) Réutiliser les blocs capturés par décalage.
- [x] [V24](JOURNAL.fr.md#v24) Comparer directement V23 au parcours sans filtre.
- [x] [V25](JOURNAL.fr.md#v25) Alterner écritures redondantes et modifications du même bloc.
- [x] [V26](JOURNAL.fr.md#v26) Mesurer le filtrage à 25 % et 10 % de redondance.
- [x] [V27](JOURNAL.fr.md#v27) Comparer zéro et une écriture redondante par trame aux périodes 1 et 8.
- [x] **[V28](JOURNAL.fr.md#v28)** Mesurer le filtrage sur les scènes réelles du profil V5 avec un
  état persistant entre trames, aux ordres de passage croisés.
- [x] **[V29](JOURNAL.fr.md#v29)** Instrumenter la conversion de `gba_play.c` et la durée par trame,
  comparer version instrumentée et normale, compléter le profil M2 des postes vidéo.
- [x] **[V30](JOURNAL.fr.md#v30)** Mesurer les listes de sprites actives par ligne, la réutilisation
  des rangées de tuiles et la composition SIMD des lignes opaques ; rejeter les variantes plus coûteuses.
- [x] **[V31](JOURNAL.fr.md#v31)** Allouer une file circulaire de ressources par trame en vol, transférer
  les états et blocs dans des tampons persistants, soumettre sans attente CPU par trame.
- [x] **[V32](JOURNAL.fr.md#v32)** Exposer les choix logiciel, Vulkan et comparaison dans deepeel,
  compter les appels au compositeur logiciel et signaler explicitement l’indisponibilité GPU.
- [x] **[V33](JOURNAL.fr.md#v33)** Isoler les ressources vidéo de `gba_machine.c` des instantanés et clés
  de couverture ; invalider à la restauration et aux fourches, reprendre la première trame complète.
- [x] **[V34](JOURNAL.fr.md#v34)** Générer le corpus synthétique à la construction (modes 0 à 5, pages,
  HBlank, DMA, fenêtres, mélange, sprites, reprise de fourche) avec diagnostics et égalité machine.
- [x] **[V35](JOURNAL.fr.md#v35)** Décider du défaut vidéo après V28 à V34 : proposer Vulkan seulement
  si le coût hôte baisse sans régression du p95, sinon garder le choix explicite et nommer le coût dominant.

## Audit du plan (27 décembre 2026)

Le plan détaillé [PLAN-GBA-VULKAN.fr.md](PLAN-GBA-VULKAN.fr.md) marquait encore ouvertes deux étapes
démontrées par V3 à V5 : le module Vulkan optionnel avec test hors écran, shaders précompilés,
intégration aux exports et construction sans Vulkan, et le choix du lecteur PC (`--video sdl|vulkan`,
SDL par défaut, repli explicite). Elles sont désormais cochées avec leurs preuves. La décision du
défaut reste ouverte jusqu’à V35, car V5 avait déjà mesuré un p95 présenté dégradé sur deux scènes.

Les jalons manquants du plan détaillé sont V28 à V35 ci-dessus. V28 précède l’activation du filtre :
V23 suppose une capture initiale complète à chaque trame dans le banc, alors qu’une lecture continue
réutilise les marques entre trames et doit conserver une copie de référence persistante. V29 ferme le
premier point de la section 1 après M2, V30 le second, V31 le dernier point ouvert de la section 3,
V32 à V34 les points ouverts de la section 4 et V35 la décision de défaut. Les mentions « blocs
256 o/1 Kio » et « HD affine » encore ouvertes dans le document amont sont rapprochées de V2 et V6,
sans être transposées aux autres modes.

## Contrôles de reprise

Depuis memscan, avec les binaires construits pour les révisions à contrôler,
adapter le chemin de m0recomp à la construction locale.

```sh
ctest --test-dir build -R '^(arm_isa|core_gp32|core_gba|gba_video_choice|gp32_regs_parity|gba_regs_parity|arm_poll|gba_native_check|gba_live_native)$' --output-on-failure
ctest --test-dir build -R '^core_outputs$' --output-on-failure
python3 -B tools/gp32_profile/test_gba_waits.py ../m0boy/build-ws/bin/m0recomp
```

Le 27 décembre, les dix tests ciblés (dont `core_outputs`), `gba_video_choice`
(zéro écart soft/Vulkan/compare), les 11 tests GBA m0boy et les tests
`tools/gp32_profile` (y compris `test_gba_waits.py` en modes fidèle, attente
événementielle, horloge groupée et `--gba-port`) ont réussi. `gba_video_choice`
exige `fix_gba_video.gba` et un périphérique Vulkan (sinon code 77) ; la
fixture AOT exerce VCOUNT en ARM depuis la ROM et l’IWRAM, puis une boucle
Thumb avec préchargement, les deux valeurs de `M0_ARM_PORT_CLOCK` et le mode
`M0_ARM_PORT`. Ces contrôles ne couvrent pas encore une partie complète ni
la validation longue du mode port. Les validations longues GP32 j58/j59 en
mode port et leur limite de coalescence d’IRQ sont consignées dans le
[contexte permanent](../gp32/PLAN.fr.md#contexte-permanent).
Pour une comparaison externe, suivre [SYNC](SYNC.fr.md). Résoudre tout film
par TASVideos via `deepeel tasdb emu` ou `tools/tasmeta.py`. Garder les ROM
hors dépôt et les résultats locaux dans `output/`.

## Entretien à chaque étape

1. Au début, lire la reprise et vérifier les révisions des deux dépôts.
   Si le code a changé, contrôler les hypothèses avant de reprendre les chiffres.
2. En fin d’étape, consigner date, révisions, commandes, entrées, résultats,
   premier écart et limites dans le [journal GBA](JOURNAL.fr.md) ou le
   [journal ARMv4T](../gp32/ARMv4T.fr.md) pour le travail partagé.
3. Cocher uniquement les jalons démontrés, avec lien vers leur preuve.
   Actualiser aussi le plan détaillé concerné. Rouvrir un jalon en cas de régression.
4. Remplacer la rubrique de reprise en tête par l’état courant, le blocage
   éventuel et la prochaine action vérifiable. Conserver l’historique dans les journaux.
