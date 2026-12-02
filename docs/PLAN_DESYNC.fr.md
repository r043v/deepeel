# Plan de réalisation de deepeel desync

## Objectif et périmètre

Un seul outil doit rejouer le même TAS sur au moins deux émulateurs, capturer
leurs états au même événement émulé et isoler la première divergence
reproductible. Chaque plateforme ajoute ses repères et ses domaines matériels.
Le moteur de rejeu, le protocole, la comparaison et la restitution sont
communs. L’[inventaire des outils existants](DESYNC.fr.md) indique le code à
réutiliser et ses limites.

La commande historique `deepeel desync A.dsy B.dsy` conserve sa syntaxe et
ses résultats. Une session orchestrée s'ouvre à nouveau depuis son répertoire.

```sh
deepeel desync run --rom /chemin/jeu.gbc --movie /chemin/film.bk2 \
  --bios /chemin/cgb.bin --reference /chemin/bizhawk-2.3.2/libgambatte.so \
  --frames 500 --core m0boy --core source --out output/diagnostic
deepeel desync inspect output/diagnostic
```

On peut répéter `--core` pour ajouter des références. `source` sélectionne
l’émulateur et la version du film selon TASVideos. Chaque résultat identifie
le couple comparé et sa première divergence. Plusieurs émulateurs concordants
apportent des éléments de diagnostic. Le rapport conserve leur provenance
pour que la décision de fidélité puisse être vérifiée.

## Mise en œuvre en cours

[Le premier format et les commandes de capture](DESYNC.fr.md#premiers-flux-synchronisés)
sont disponibles. Les cœurs intégrés partagent le contrat `DpMachine`,
la capture du démarrage et le point de capture commun
du rejeu TAS. La comparaison est aujourd'hui au bord de trame.
[Le rejeu orchestré GBC](DESYNC.fr.md#rejeu-gbc-sur-deux-cœurs) ajoute
le manifeste, le pilote Gambatte de BizHawk 2.3 et 2.3.2 et les états
natifs aux points de reprise appariés. La reprise orchestrée et les
repères matériels plus fins restent à implémenter. Le même superviseur
[lance les cœurs par plateforme et accepte un pilote externe](DESYNC.fr.md#pilote-externe-et-rejeu-snes).
[Le rejeu de 4540M avec lsnes](DESYNC.fr.md#état-machine-de-smashmaniac-avec-lsnes)
capture les mémoires et les registres du S-CPU et produit des états natifs
appariés. [Le rejeu de 6212M avec BizHawk 2.5.2](DESYNC.fr.md#état-machine-de-lehulk-avec-bizhawk)
utilise le même encodeur et vérifie le curseur de l'état natif. Le repère
matériel commun, la reprise de ces états et le pilote Snes9x 1.43 v9 restent
ouverts.

## Architecture

### Session et entrées

- Résoudre publication, trames et version source avec `tasdb`. Vérifier les
  empreintes du film, de la ROM, du BIOS et de l’état initial. Inscrire ces
  données, les versions effectives des cœurs et leurs réglages dans un
  manifeste. Si la version exacte est indisponible, arrêter le mode de rejeu
  source. Autoriser une autre référence par sélection explicite et l’identifier
  comme telle dans le rapport.
- Décrire les événements sur une timeline de film commune. Conserver les
  manettes complètes, l’ordre des événements à l’intérieur d’une trame,
  les resets, l’allumage, les directions simultanées et les données de
  départ. Les pilotes traduisent cette timeline selon leur API. Si un
  émulateur sait rejouer directement son format, vérifier la correspondance
  entre son curseur de film et les événements déclarés.
- Partir de `DpMachine` pour les cœurs intégrés, des primitives libretro
  pour les bibliothèques et des harnais existants pour les processus
  externes. Isoler les cœurs à état global par processus lorsqu’il faut
  en lancer plusieurs. Déclarer l’avance par trame, événement ou instruction,
  la visibilité du bus, les domaines lisibles et la capacité de restaurer.
  Prévoir arrêt, erreur et fin de film dans le protocole.

### Points de comparaison

- Une capture porte la position dans le film, le type de repère et son
  occurrence. Elle porte aussi trame locale, phase et compteur matériel
  lorsqu’ils existent. La plateforme définit les correspondances et le
  pilote précise à quel bord du repère il s’arrête. Un numéro de trame
  local sert au diagnostic et au calage initial.
- Réutiliser dans les adaptateurs le calage du BIOS et des entrées de
  `*_compare_reference`. Vérifier l’alignement sur plusieurs repères, puis
  contrôler sa continuité. Remonter séparément un repère absent, un
  changement de cadence et une divergence de données. Le calage automatique
  ne doit pas effacer une divergence après le démarrage.
- Capturer des domaines normalisés et versionnés, avec ordre des octets,
  taille, unités, disponibilité et adresses documentées. La lecture doit
  être sans effet sur la machine, notamment sur les E/S à effacement sur
  lecture. Les schémas couvrent progressivement CPU, mémoires, registres
  matériels, interruptions, audio, vidéo, DMA et coprocesseurs.
- Enregistrer à côté les **états natifs restaurables** avec leur repère,
  curseur d’entrées et version de pilote. À la reprise, restaurer chaque
  état sur son propre cœur puis vérifier les empreintes à un repère connu.
  Un pilote limité aux domaines mémoire reste utilisable pour comparer,
  avec sa capacité de reprise indiquée dans le rapport.

### Comparateur et rapport

- Faire évoluer DSY par un format versionné, lisible par le même outil, qui
  transporte repères, capacités, schémas et références aux états natifs.
  Valider tailles, domaines obligatoires et ordre des enregistrements avant
  toute comparaison. Un domaine absent ou incompatible produit un
  diagnostic explicite.
- Reprendre le balayage par empreintes de `gb_sync_check.py`. Garder des
  points de reprise appariés et un historique borné en mémoire, avec
  stockage sur disque selon le budget prévu. Sur un écart, relire la
  dernière fenêtre commune en détail et produire les premiers octets
  divergents, les valeurs décodées et les événements autour de l’écart.
  `deepeel desync trace-cmp` et `desync first --unit cpu` servent de modèle au diagnostic fin.
- Distinguer premier écart brut et premier écart persistant. Les écarts
  transitoires peuvent se résorber. Parcourir la fenêtre détaillée dans
  l’ordre. Versionner les règles de comparaison, par exemple une zone
  d’allumage ou un registre indisponible, et les joindre au rapport.
- Écrire un manifeste, un résumé lisible par machine, un rapport textuel
  et les captures de la fenêtre divergente. Fournir une commande de reprise
  avec les mêmes versions et réglages. Conserver les limites de comparaison
  dans le résultat, y compris quand les domaines partagés concordent.
  La fenêtre de couverture pourra afficher l’avancement par le flux de
  référence existant.

## Jalons et critères de sortie

| Jalon | Livrable | Vérification |
|---|---|---|
| 1. Format et comparaison | Lecteur DSY1 conservé, repères explicites, comparaison par paire pour plusieurs flux, sorties texte et structurée. | Fixtures de concordance, divergence, tailles différentes, bloc absent, capture tronquée, décalage et troisième flux. |
| 2. Rejeu GBC | Pilotes m0boy et Gambatte, résolution TASVideos, capture normalisée, restauration quand disponible. | Même diagnostic que `gb_sync_check.py` à paramètres équivalents sur Pokémon Crystal. Vérifier la stabilité du premier écart après restauration et le traitement des écarts transitoires. |
| 3. Rejeu SNES | Pilotes m0boy et lsnes rr2‑β23. Schéma S‑CPU, PPU, SMP, DSP, WRAM, VRAM, A‑RAM, SRAM et DMA. Ajouter les blocs de coprocesseur quand ils sont présents. | Sur 4540M, retrouver le dernier repère commun et le premier repère divergent. Couvrir la période avant le premier reset, puis vérifier les resets intra-trame. Reproduire l’écart depuis deux états natifs. |
| 4. Références supplémentaires | Adapter Snes9x et BizHawk aux versions des publications 859M et 6212M. Importer par étapes les adaptateurs Sega, NES, MSX et PCE. | Rejouer chaque film avec sa référence exacte. Comparer les résultats avec les sondes existantes sur leurs fixtures. Les nouvelles plateformes passent par le même contrat et les mêmes tests génériques. |
| 5. Intégration et validation | Accès au diagnostic depuis le superviseur commun, sans dupliquer le moteur. Profils de compatibilité identifiés par cœur, version et réglages. | Rejeu complet des films corrigés. Rapport des divergences restantes, des événements couverts et de la précision atteinte. |

La correction suit le diagnostic. Un écart confirmé par un test matériel ou
une référence de fidélité suffisamment précise donne lieu à un correctif
dans m0boy. Une particularité établie de l’émulateur qui a enregistré le film
donne lieu à un profil TAS ciblé, à l’image du patch GB/GBC existant. Le même
rapport et le même film servent à vérifier le correctif et la conservation
du comportement par défaut. Les ROM et BIOS réels restent hors du dépôt.
