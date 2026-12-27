# GBA — cœur ARM7TDMI, recompilation et rendu Vulkan

## Reprise du 27 décembre 2026

**M1 terminée. Prochaine session GBA — M2 uniquement.** Reprendre les
[commandes, empreintes et chemins de M1](JOURNAL.fr.md#m1). Ventiler le coût
du binaire fidèle sur 300 trames et consigner les résultats avant de s’arrêter.
Ne pas lancer une autre étape après la mise à jour des documents.

M1 a comparé interpréteur et AOT sur m0boy `ded449c5` extrait de la référence
locale `origin/main`. Les 22 670 535 pas concordent sans repli AOT.
Les répertoires de travail memscan `6b6bf015` et m0boy `b4c4baf2` sont en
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
- [ ] **M2** Mesurer le binaire normal avec `perf stat -e instructions:u`,
  attribuer les coûts par symbole et contrôler le surcoût des sondes sur
  une construction séparée. Distinguer fonds, objets, composition, conversion
  et hachage. Signaler les postes absents du parcours mesuré.

## Cœur et recompilation

- [ ] **A1** Classer les coûts dynamiques des accès mémoire, sorties de région,
  refus de regroupement et attentes. Distinguer sites émis et sites exécutés.
- [ ] **A2** Étendre les séquences prouvées sûres. Tester les échéances juste
  avant, pendant et après la séquence, les IRQ, DMA, changements de préchargement
  et réécritures du code en IWRAM et EWRAM. Vérifier les observateurs de couverture.
- [ ] **A3** Pour chaque attente candidate, prouver la stabilité de la lecture,
  les dépendances entre tours et les effets visibles. Faire avancer la machine
  jusqu’au premier événement pertinent sur les chemins validés. Garder le
  chemin fidèle sélectionnable. `M0_ARM_PORT_CLOCK` conserve le coût des tours.
- [ ] **A4** Comparer aux points de synchronisation PC, registres, drapeaux,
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

- [ ] **V1** Extraire de `gba_draw_line` l’avancement des deux origines affines.
  À `LCD_HBLANK`, lire les origines courantes puis les avancer exactement
  une fois par ligne visible, même en blanc forcé. Préserver l’ordre du DMA
  et de l’IRQ HBlank. Tester l’état machine avec et sans calcul des pixels.
- [ ] **V2** Capturer les registres et versions de VRAM, OAM et palette par
  ligne. Couvrir les écritures CPU, DMA, BIOS HLE et AOT. Fermer chaque trame
  avant le DMA VBlank. Rejouer sur CPU avec égalité ligne par ligne, y compris
  lors de changements de palette à chaque HBlank.
- [ ] **V3** Calculer hors écran le mode 3 sur GPU à partir des états capturés.
  Comparer les 38 400 couleurs BGR555 avant conversion. Signaler la première
  coordonnée divergente, la ligne, les registres et les versions utilisées.
- [ ] **V4** Étendre aux modes 4 et 5, puis 0 à 2, objets, fenêtres et effets.
  Valider chaque ajout contre le logiciel à 1×. Tester le budget des objets,
  les égalités de priorité et la transparence.
- [ ] **V5** Intégrer les shaders aux exports PC. Viser une soumission par
  trame sans attente par ligne. Comparer logiciel, Vulkan hors écran et
  Vulkan présenté après chauffe, à entrées égales. Publier coût CPU, volume
  transféré, temps GPU, médiane et 95e centile de bout en bout. Garder le
  logiciel par défaut tant que les critères du plan vidéo restent ouverts.
- [ ] **V6** Évaluer séparément la haute résolution affine après parité à 1×.

## Contrôles de reprise

Depuis memscan, avec les binaires construits pour les révisions à contrôler,
adapter le chemin de m0recomp à la construction locale.

```sh
ctest --test-dir build -R '^(core_gba|gba_regs_parity|gba_native_check|gba_live_native)$' --output-on-failure
python3 -B tools/gp32_profile/test_gba_waits.py ../m0boy/build-ws/bin/m0recomp
```

Le 27 décembre, les quatre tests et la fixture AOT ont réussi avec les binaires
locaux existants. La fixture exerce VCOUNT en ARM depuis la ROM et l’IWRAM,
puis une boucle Thumb avec préchargement et les deux valeurs de
`M0_ARM_PORT_CLOCK`. Ces contrôles ne couvrent ni les shaders ni une partie complète.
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
