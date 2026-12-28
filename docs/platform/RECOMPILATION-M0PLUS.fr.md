# Recompilation Cortex-M0+ — contexte permanent META et Pokitto

## Décision et reprise au 28 décembre 2026

**Sortir gm0 entièrement du parcours META et Pokitto.** Aucun usage comme oracle, bibliothèque,
source à recopier, repli, lanceur ou dépendance de test. Le seul interpréteur de référence sera
`m0_cpu.c` sur la même machine que le code traduit. Cette décision concerne les firmwares
ARMv6-M en entrée de `m0recomp --system meta|pokitto --target pc`. La cible de sortie
`--target meta` d'autres consoles est un sujet distinct.

**Prochaine action — étape 1.** Extraire le modèle Pokitto de deepeel vers le runtime commun
de m0boy et brancher le projet PC sur ce modèle. Prouver sur une construction propre que la
génération, la compilation et les tests des deux cartes fonctionnent sans le répertoire gm0.
Le retrait reste à faire. Cette page tient lieu de plan et de journal pour les deux cartes.
À chaque reprise, actualiser la prochaine action, les révisions, commandes, résultats et écarts par carte.

Suivre le [modèle fidèle](../RECOMPILATION-MODELE-SATURN.fr.md), conservé derrière une option,
puis le [portage natif](../RECOMPILATION-PORTAGE.fr.md), cible finale. Respecter la
[norme de couverture](../COUVERTURE.fr.md). Voir aussi les [commandes d'exploration](m0plus/COUVERTURE.fr.md),
[l'historique des mesures](m0plus/RECOMPILATION.fr.md) et
[l'audit des périphériques](../audits/m0plus.fr.md) à revalider avant correction.

## Audit du code

Sources relues dans memscan `77ca3aee` et m0boy `a801a6f2`. Les chemins m0boy ci-dessous
sont relatifs à `../m0boy`. Les adresses décrivent les modèles logiciels.

| Point | Gamebuino META | Pokitto |
|---|---|---|
| Flash et RAM principale | `0x4000`, `0x20000000` | `0`, `0x10000000` |
| Machine deepeel | SAMD21 partagé avec m0boy | LPC11U68 local dans `src/mach/m0plus_machine.c`, banques SRAM1 et USB distinctes |
| Exécution PC testée | `m0_headless`, budget `samd21_room` | `m0_native_pc`, budget `m0_machine_room`, CPU/SRAM/NVIC sans la carte complète |
| Projet PC généré | autonome, `samd21.c` et `m0_pc.c` | deuxième chemin pour les périphériques, encore dépendant de gm0 |
| Visibilité dans deepeel | `wram`, `cpu_regs`, rendu RGB565 converti | mêmes deux domaines, banques annexes absentes des domaines, `m0_render` renvoie 0 |

- Le CMake de deepeel lie `targets/m0plus/runtime/{m0_cpu,m0_machine,samd21}.c`.
  `src/mach/m0plus_isa.c` décrit le flot Thumb et `src/profiles/m0plus.c` les registres.
  Une entrée de profil ne démontre pas le comportement du périphérique. Par exemple,
  `pk_tick` ne traite que MR0 et déclenche les bits 16 et 17. Vérifier les vecteurs,
  le préscalage et les modes de comparaison avant de faire de ce modèle une référence de carte.
- `recompiler/src/system/m0plus/generator.cpp` émet des chaînes C par page avec budget
  d'évènements et repli interprété. La couverture v1 désigne les têtes en offsets fichier
  (`dp_rom_index`, puis ajout unique de la base flash). `M0_COVERAGE` recueille les têtes
  manquantes. Une tête déjà traduite peut encore être interprétée à une échéance.
  Zéro manque ne prouve donc ni zéro repli ni un portage par fonctions.
- Pour Pokitto, le générateur copie encore `gm0.c` et ses dépendances, produit
  `gm0_native.inc` et crée `m0_firmware_pc` et `m0_board_test` sur cet autre moteur.
  `tests/test_m0plus_e2e.py` vérifie déjà l'absence de `gm0.c` pour META seulement.
  Le banc CPU Pokitto ne valide donc ni l'écran, ni le son, ni la SD du firmware.

## Journal de vérification du 28 décembre

Sur le build existant, sans reconstruction préalable des outils, depuis memscan :

```sh
ctest --test-dir build -R 'm0plus|_(meta|pokitto)$' --output-on-failure
```

**5/5 réussis** en 26,83 s. `vectrex_m0plus_explore`, les deux `cov_loop_*` et les deux
`bench_*`. Pour chaque carte, 2 lignes initiales, 29 têtes manquantes recompilées,
aucun manque résiduel et empreintes identiques entre les deux constructions.
`tests/cov_loop.py` utilise 3 trames META et 40 pas Pokitto. Les deux configurations
désactivent la vérification des jetons de provenance (`no_tokens`).

| Instructions hôte par instruction invitée | AOT par pages | Interpréteur |
|---|---:|---:|
| META | 12,33 | 218,78 |
| Pokitto | 18,67 | 200,67 |

Boucle synthétique Thumb de neuf instructions avec accès RAM, delta de 900 000 instructions
invitées. Observations CPU uniquement. Aucun firmware réel, essai matériel ou rejeu audiovisuel
dans cet audit. Les tests propres à m0boy n'ont pas été relancés.

## Manques relevés à la relecture (28 décembre 2026)

Lecture de code sur m0boy `a801a6f2`, sans essai.

| Manque | Constat | À faire, et à quelle étape |
|---|---|---|
| **gm0 sert aussi ailleurs** | `compile.sh` s'en sert pour `play.sh` (parties jouées et enregistrées, META, Pokitto, **ESPboy**) et pour les profils de cycles des firmwares de m0boy ; `gm0/aka.c` porte le chemin AKA. Le retirer « du parcours META et Pokitto » ne dit pas ce que deviennent ces usages. | Avant l'étape 1 : inventaire des usages. Ceux qui restent le gardent explicitement ; les autres passent sur la machine commune **avant** la suppression (enregistrement des boutons, rejeu en couverture, cycles par fonction). Aucun outil ne disparaît sans remplaçant ou accord du propriétaire. |
| Licence et dépôt | `gm0/LICENSE` : composants de r043v, relicenciés MIT pour m0boy. | Reprendre son code dans la machine commune serait permis, mais la décision du plan l'exclut : écrire depuis la documentation. |
| Écarts de l'audit périphériques | [L'audit du 27/12](../audits/m0plus.fr.md) donne des écarts à impact élevé, non contre-vérifiés, que le plan ne liste pas : polarité des boutons Pokitto, PLL jamais verrouillée (base de temps fausse), CT32B limité à MR0 avec de mauvais numéros d'IRQ (l'audio ne se déclenche jamais). | Étape 1 : revérifier chacun en unifiant la machine, avec un test par écart confirmé. Ne pas reproduire ces écarts dans le module commun. |
| Instructions hors ARMv6-M | `m0_cpu.c` exécute `CBZ`/`CBNZ`, absents d'ARMv6-M d'après le manuel cité par l'audit. | Étape 4 : faute comme le matériel, en interprété et en AOT, avec test ; vérifier les autres encodages indéfinis. |
| **Aucun natif en campagne** | Le profil Cortex-M0+ de deepeel ne pose pas `.scout`. | Après l'étape 2 : étape **2bis**, `.scout` pour les deux cartes, replis réinjectés, empreintes égales à l'instrumenté. |
| Parties enregistrées | Les films TAS n'existent pas pour ces consoles ; les sessions d'entrées en tiennent lieu et aucune étape ne les rejoue. | Étape 2 : une session de référence par carte, rejouée sans adaptation en interprété, AOT puis port. |
| Coût | L'étape 5 publie des temps hôte sans objectif. | Références : 12,33 (META) et 18,67 (Pokitto) instructions hôte par instruction invitée ; les relever à chaque étape, un recul se consigne. |
| Rendu | Les deux cartes dessinent au CPU : un tampon à afficher. | Étape 3 : l'envoyer au shader commun (RGB565, et palettes Pokitto), image identique au logiciel à l'échelle 1. |

**Ordre conseillé :** inventaire de gm0, 1, 2, 2bis, 3, 4, 5.

## Étapes et critères de sortie

1. **Unifier la machine et retirer gm0.** Déplacer l'état LPC11U68, le bus, les banques,
   les entrées et les horloges dans `targets/m0plus/runtime` sur `M0Machine`. Garder dans
   deepeel les observateurs, domaines et adaptateurs de sauvegarde. Relier les deux CMake
   et le générateur au même module. Faire passer l'hôte Pokitto par ce bus en interprété
   et en AOT. Supprimer la copie des sources, l'émission parallèle, les anciennes recettes,
   lanceurs et mentions générées. Migrer les assertions de `test_m0plus_e2e.py` et les
   contrôles utiles de `gm0_scs` et `profile_gm0_sessions` vers la pile commune.
   Réutiliser la fenêtre PC commune de m0boy. Signaler explicitement les périphériques
   encore absents. **Sortie** — génération en répertoires vides sans les anciennes sources,
   contrôle des dépendances et des projets produits, lecture/écriture GPIO, timer et
   restauration des trois banques Pokitto testées. Rejouer les cinq tests et les CTest
   m0boy `m0plus_cpu_core`, `m0plus_random`, `m0plus_native_end_to_end` migrés.
2. **Rendre les comparaisons reproductibles.** Brancher les captures des deux hôtes sur
   `deepeel desync`. Fixer firmware, état initial, entrées, SD et points d'arrêt identiques.
   Ajouter aux domaines les drapeaux et masques CPU, exceptions, SysTick/NVIC, banques
   annexes et état des périphériques. **Sortie** — deux exécutions identiques puis une
   faute injectée sur fixture dont desync localise le premier écart pour chaque carte.
   Traquer toute divergence avec desync et y intégrer tout diagnostic manuel générique.
3. **Valider les cartes.** Tester d'abord les interruptions, WFI et réveils, puis les
   transferts écran, boutons, son et SD. META — SERCOM, DMAC, TC et DAC.
   Pokitto — CT32B, GPIO, SSP, affichage et audio. Vérifier les comportements contre
   documentation constructeur et traces indépendantes disponibles. Un même bus partagé
   peut masquer une erreur commune. **Sortie** — fixtures avec résultats attendus et
   captures comparables des pixels, échantillons, écritures SD et IRQ sur chaque carte.
4. **Fermer la couverture et qualifier l'AOT fidèle.** Tester branches, IRQ, appels
   indirects, instructions longues à cheval sur deux pages et code copié en RAM.
   Rattacher les copies verbatim aux offsets flash, vérifier les octets avant exécution
   traduite et invalider les blocs modifiés. Compter séparément inconnus, instructions
   non émises, code modifié et replis de budget. **Sortie** — boucle de réinjection stable,
   chaque repli expliqué, égalité interpréteur/AOT aux échéances, cycles compris.
5. **Porter par fonctions.** Commencer par une fonction feuille commune aux fixtures,
   puis appels directs, registres locaux et sorties indirectes contrôlées. Synchroniser
   aux attentes et retours de boucle, traiter les périphériques connus par appels directs.
   Conserver l'AOT fidèle sélectionnable. **Sortie** — comparer fidèle et port par desync
   aux mêmes évènements observables, sans imposer le même nombre de pas. Publier par
   carte les écarts, replis, temps hôte et part réellement portée sur firmware utilisateur.
   Garder les firmwares hors dépôt et générer les fixtures dans le répertoire de build.
