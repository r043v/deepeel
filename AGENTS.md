# Working on deepeel

deepeel découvre la memory map des ROMs : registre matériel par plateforme,
exploration autonome à fourches (les deux issues de chaque conditionnel, forks
d'IRQ), tout consigné (exécution, lectures de données, accès registres, copies
ROM→VRAM, changements de banque), stats de nécessité par section, fenêtre SDL2
temps réel. Démarrer par `README.md`, puis `docs/README.md` (index et rangement de la doc). La norme de
couverture commune à toutes les plateformes (techniques exigées, typage,
sources, frontière différée, feuille de route) est `docs/COUVERTURE.fr.md`.

## Règles

- **Une seule fenêtre pour tous les modes de toutes les plateformes.** Recompilé, portage natif, interpréteur, rendu
  logiciel ou Vulkan : chaque programme PC ouvre la même fenêtre, et toute fonction (affichage, échelle, filtres, plein
  écran, manettes, états, instantané F5, enregistrement et rejeu des commandes) s'écrit une seule fois dans le module
  commun. Tout doit être mutualisé. Vaut pour les vues de deepeel comme pour les jeux de m0boy (chacun sa pile commune).
- **desync obligatoire pour traquer une divergence.** Toute divergence (écran, état, son, temps) se traque avec
  `deepeel desync`, contre une référence. Si un reverse manuel a été nécessaire (script à part, lecture de dumps,
  comparaison à l'œil), il doit être suivi d'une modification de desync qui remonte seul ce cas non géré, de façon
  générique (aucun cas propre à une ROM), essayée sur la capture du cas et commitée.
- **Aucune ROM dans le dépôt.** Les fixtures de test sont générées à la
  construction par `tests/build_fixtures.py` dans le répertoire de build ;
  les ROMs réelles restent hors du dépôt (essais manuels dans `output/`,
  ignoré).
- Les changements du noyau d'exploration (`src/explore/core.c`) doivent garder la
  suite verte : `ctest --test-dir build --output-on-failure` (`test_core`,
  `test_coverage`, fixtures du noyau). Contrats épinglés : les deux côtés d'un
  conditionnel, l'éviction par contexte, les enregistrements de copie, la timeline
  de banques, le verdict `required`/`forced`, le bornage des boucles. Le noyau est
  le seul moteur (les moteurs historiques sont retirés).
- Un fork d'exploration est borné par défaut (budget de pas, cap d'arrière-branche,
  cap de forks par site, compteur de saturation rapporté, jamais silencieux). Exception
  décidée par le propriétaire : `--unbounded` lève ces plafonds (cap de forks, file,
  spool, chemins, pas, arrêt mémoire) ; ce que la RAM ne tient pas va sur le disque
  (`spool.bin` dans `<sortie>.state`) pour exploration ultérieure. La couverture prime
  sur le temps et les ressources ; le seul arrêt est l'épuisement ou SIGINT. Le
  pruning « les deux côtés déjà couverts » reste : il n'ajoute aucun code.
- Les clés ROM sont des index compacts `bank * 0x4000 + (addr & 0x3FFF)`
  (`dp_rom_index`) — jamais `bank << 16`. Toute nouvelle structure indexée par
  la ROM utilise cet index.
- L'exécution hors ROM (pc ≥ $8000, code en VRAM/WRAM) est comptée
  (`exec_outside`). Quand une boucle de copie verbatim ROM→WRAM a produit ces
  octets, l'exécution est rattachée à leurs octets source en ROM
  (`exec_wram_rom`) : le code copié puis exécuté en WRAM est du code de la ROM.
- Un changement visible dans les rapports ou la fenêtre incrémente la version
  dans `CMakeLists.txt` (projet) ou est noté dans `docs/platform/<plateforme>/JOURNAL.fr.md`, ou `docs/JOURNAL.fr.md` s'il est commun.
- **Un patch ancien est possiblement faux.** Patcher un problème de fidélité
  réel implique qu'un ancien patch n'était peut-être qu'un bidouillage partiel
  du même problème, ou un effet de bord : avant de conserver, d'empiler ou de
  généraliser un correctif, le réexaminer avec les oracles (Saturnus, Ymir,
  Yabause, la doc matérielle) et vérifier qu'il reproduit encore ses mesures.
  Table de référence : `docs/platform/saturn/cpu/SH2.md`.
- Les nombres produits sur ROMs réelles sont des observations de l'outil
  (machine concrète, RAM à zéro, registres événementiels statiques) — pas des
  mesures de matériel. Ne pas les présenter comme telles.
- **L'API TASVideos est la source unique et obligatoire des métadonnées d'un film TAS** (émulateur et version
  de publication/soumission, nombre de trames…) : `deepeel tasdb emu ROM TRAMES` (base locale `deepeel tasdb
  sync`), via `tools/tasmeta.py` pour les outils Python. Jamais l'en-tête du film (un BK2 « 2.3.0 » peut ne
  se synchroniser qu'en 2.3.2), jamais de mémoire : un outil qui rejoue un film s'arrête si l'API ne le résout pas.
- Langue : code et identifiants en anglais, commentaires en anglais, docs
  utilisateur en français.

- **Un seul Z80, le générique.** Toute machine à Z80 utilise l'interpréteur commun (`m0boy/targets/sg1000/runtime/z80.c`)
  et le traducteur commun (`m0boy/recompiler/src/cpu/z80/`), code exécuté en RAM compris ; en mode rapide, sa version
  portage partout où c'est possible. Aucun second Z80.
- **But : la couverture augmentée, quoi qu'il arrive.** Chaque technique du noyau
  doit exister sur toutes les ISA où c'est techniquement possible ; « pas encore
  implémenté » n'est pas « impossible ». Une limite n'est déclarée que si elle est
  réellement technique, et elle est justifiée dans la doc.

## Recompilation

- Toute recompilation suit les deux modèles : `docs/RECOMPILATION-MODELE-SATURN.fr.md` (machine fidèle, conservée
  derrière une option et utilisée comme oracle) et `docs/RECOMPILATION-PORTAGE.fr.md` (vrai portage natif, la cible).
  Cela vaut pour toutes les plateformes, Saturn d'abord, puis GBA et GP32.

## PICO-8 — contexte permanent

Avant toute étape PICO-8, lire `docs/platform/pico8/PLAN.fr.md` et la dernière entrée de
`docs/platform/pico8/JOURNAL.fr.md`, y compris pour le travail dans m0boy. À chaque étape, même partielle
ou bloquée, consigner révisions, commandes, résultats et écarts dans le journal puis actualiser le plan
(état, décisions, prochaine action vérifiable). Garder les deux fichiers à jour avec les changements.

## GBA et GP32 — reprise par étape

Pour le cœur, la recompilation et la vidéo, lire et actualiser à chaque étape
`docs/platform/RECOMPILATION-GBA-GP32.fr.md` (contexte permanent commun), puis lire le plan de la plateforme
(`docs/platform/gba/PLAN.fr.md` ou `docs/platform/gp32/PLAN.fr.md`).
Traiter une seule étape par session. Consigner les commandes, les révisions,
les résultats et les écarts dans le journal concerné. Actualiser le plan avec
la prochaine action vérifiable puis s’arrêter pour permettre un clear.
Une compaction en cours de travail ne change pas l’étape.

## GP32 — ARMv4T

- Réécrire le CPU depuis zéro et supprimer entièrement l’ancien interpréteur,
  y compris des projets générés et des chemins de repli. Aucun code externe,
  aucune reprise de code des anciens moteurs. Les témoins de transition
  servent uniquement à comparer les résultats. Le cœur original commun
  ARM920T/ARM7TDMI doit fournir la sémantique de l’exécution et de l’AOT.

## Commits

- L'auteur d'un commit reste la session git (r043v) ; un agent qui a fait le
  travail signe avec `Co-Authored-By: GLM <noreply@z.ai>` (ou son propre nom
  pour un autre agent). Jamais de travail d'agent anonyme.
