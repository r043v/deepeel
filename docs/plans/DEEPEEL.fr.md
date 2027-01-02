# Deepeel — campagne, workers et fenêtre commune

**Reprise du 28 décembre 2026** · Base de lecture `514f5c3c` et arbre de travail en cours. Audit du code et tests ciblés. Les coûts ci-dessous sont des hypothèses à mesurer. Aucun gain de débit ni résultat sur matériel n’est revendiqué.

**Prochaine action** — Sessions 01 (P0a) et 02 (P0b) livrées, relevés en fin de fichier. **S’arrêter pour relecture.** La session suivante proposée est P6bis (natif temporaire sur les profils qui n’en ont pas, avec la justesse du natif), selon l’ordre conseillé ; la première expérience est décrite à la fin du relevé. La cible complète est Vulkan, écrans des workers compris.

À chaque reprise, lire [la norme de couverture](../COUVERTURE.fr.md), ce fichier et le dernier relevé. Ajouter en fin de fichier la révision, la commande, le contexte machine, les résultats, les écarts et la prochaine expérience. Ne cocher une étape qu’après son test de sortie. Garder les paramètres de référence sélectionnables pendant les comparaisons.

## Mode de reprise

Une session traite une ligne du tableau. Commencer par vérifier le dernier état consigné et les modifications locales. À la fin, inscrire les résultats reproductibles, les limites et la prochaine ligne. Une étape partielle reste ouverte. Les lots P0 à P6 plus bas donnent les contrats détaillés.

| Session | Livrable limité à cette session | Preuve de sortie |
|---|---|---|
| 01 · P0a | Banc de mesure de la boucle et des commandes, sans changer l’ordonnancement | Trace de deux workers, une fusion, un redimensionnement, un changement de tâche, une entrée et une sortie de Play. Publier p50, p95, p99 et maximum |
| 02 · P0b | Identité des tâches et comptabilité de couverture | Rejouer une trace avec fusion tardive, arrêt et reprise. Réconcilier file, abandons, reprises et union |
| 03 · P1a | Publications versionnées des pixels, de la phase et de la progression | Aucune image affectée au mauvais worker après compactage. Une même séquence ne déclenche qu’un transfert |
| 04 · P1b | Séparation de la supervision et de la présentation | Injecter un travail lent de 2 s pendant Play. Vérifier que commandes, retour et fermeture restent traités |
| 05 · P1c | Carte et chiffres issus de la même révision | Aucune course constatée sous charge. Identité des totaux avec un recalcul complet |
| 06 · P2a | Une boucle de fenêtre pour toutes les vues et combinaisons de modes | Un propriétaire de la fenêtre et des événements même avec watch et mapwin simultanés |
| 07 · P2b | Grille, carte et bandeau adaptatifs | Matrice tailles/DPI, pagination et clics déterministes jusque sur la dernière tuile |
| 08 · P2c | Session humaine fiable, états et son | Acquittements sauvegarde/chargement, reprise après erreur, test clavier et manette, cadence invitée vérifiée |
| 09 · P2d | Prise en main à la demande depuis un worker | Instantané à la prochaine frontière sûre, filiation conservée, worker autonome inchangé, reprise et apport de couverture vérifiés |
| 10 · P3a | Cache des textures et de la carte, transferts bornés | Trame stable sans nouveau transfert. Coûts GPU et mémoire mesurés pour 1, 16 et 64 écrans |
| 11 · P3b | Validation du rendu Vulkan et choix de l’interface de rendu | Comparer le pilote SDL Vulkan à l’oracle logiciel. Documenter les fonctions qui nécessitent effectivement une API Vulkan directe |
| 12 · P4a | Admissibilité commune, motif du choix et du refus | Tests déterministes des quotas, de la réserve ciblée et de l’équité |
| 13 · P4b | Classement et éviction mesurés | Comparaison à ressources égales, y compris sous pression et après reprise |
| 14 · P5 | Une variante de run par session, dans l’ordre du tableau P5 | Même corpus et mêmes budgets, décision documentée pour chaque variante |
| 15 · P6a | Déclenchement et clôture de l’inférence | Trace des seuils, du délai, du coût et des cibles réutilisées |
| 16 · P6b | Déclenchement, reconstruction et arrêt du natif temporaire | Comparaison par profil, échec et reprise instrumentée inclus |
| 17 · Bilan | Campagne de non-régression et publication des réglages retenus | Suite complète, matrices de construction et de rendu, résultats et limites dans les journaux |

### Architecture commune visée

- **Présentation** — Le thread principal possède la fenêtre, les événements, les entrées, la scène et la présentation. Le même module traite raccourcis, plein écran, mise à l’échelle, filtres, manettes, états, captures et enregistrement/rejeu. Chaque vue fournit contenu et actions disponibles. Les profils décrivent les capacités, les formats, les commandes et la cadence de la machine.
- **Supervision** — Un producteur indépendant est propriétaire des processus, des files et des décisions. Il publie une vue immuable des tâches actives et des phases. La présentation garde la dernière vue prête. Aucun accès à un pointeur de Task après réorganisation de la pile. Aucune attente de compilation, de compression, de sauvegarde ou de lecture de répertoire dans la boucle graphique.
- **Échanges** — Pour les images, la plus récente suffit. Pour les commandes, les changements de phase, les erreurs et la couverture, prévoir identifiant, séquence, acquittement et reprise. Un clic porte le couple tâche/génération visible au moment du clic. Un retard ne doit jamais transférer la commande au remplaçant du worker.
- **Vues à réunir** — Campagne et Play dans auto.c, visualisation de fichiers dans liveview.c, watch et mapwin dans windows.c, banc de comparaison dans watch.c, vues libretro dans lr_cmd.c. Inventorier aussi les options CLI qui demandent plusieurs vues. Les consolider dans des panneaux ou onglets du même hôte. Le mode sans interface reste indépendant de SDL et de Vulkan.
- **Rendu** — Le pilote Vulkan fourni par SDL est le premier chemin à mesurer. Garder la possibilité de limiter SDL aux événements et à la surface si la gestion des transferts, des synchronisations ou des filtres exige Vulkan direct. Dans les deux cas, une scène et un seul jeu de commandes pour toutes les vues. Les machines continuent à produire leurs pixels indépendamment du choix du compositeur.
- **Activité visible** — Afficher en permanence préparation, attente RAM/E/S, inférence, export du profil, compilation initiale ou reconstruction, exécution native, retour instrumenté, sauvegarde et fin. Fournir temps écoulé, cause, seuil suivant, révision, dernier résultat et accès au journal. Le statut doit rester lisible dans Play, en plein écran et pendant la finalisation. Une durée inconnue reste indéterminée.

### Première expérience à réaliser en session 01

Utiliser des fixtures générées dans le build et un répertoire de sortie neuf. Fixer deux workers effectifs et consigner la méthode de limitation. Désactiver la recherche de films pour ce premier essai. Ajouter les horodatages monotones avant et après supervision, attente des verrous, lecture des phases, fusion, carte, envoi des textures, présentation et traitement des entrées. Mesurer aussi le délai entre commande, lecture par l’enfant et première image correspondante. Conserver les traces brutes dans output/.

Réaliser trois passages comparables sans interface, avec rendu logiciel et avec Vulkan quand disponible. Scénario de 90 s avec redimensionnement, clic sur une tuile, sauvegarde, chargement, retour à la grille et arrêt. Enregistrer toute pause supérieure à 100 ms avec l’opération en cours. Ce seuil est une alerte de diagnostic. Si la fixture termine trop vite, employer une fixture dédiée reproductible. Publier la distribution et les trois opérations les plus coûteuses. S’arrêter après le relevé pour décider du premier correctif.

## De la ROM au bilan

Le chemin étudié est la campagne automatique de `src/explore/auto.c` (`dp_auto_campaign`). Distinguer les processus du superviseur, les threads du noyau (`core_threads.c`, `core_workers.c`) et les fourches de la machine. Une éviction de processus, une éviction de contexte du noyau et une branche différée sur disque ont des effets différents.

1. Charger les films, l’union des découvertes et les résultats partiels. Le balayage initial marque le remplissage probable. Restaurer la pile et ajouter les films manquants. Isoler les versions voisines avant transposition.
2. Choisir les tâches admissibles, dimensionner CPU, RAM et disque, lancer les enfants. Chaque enfant instrumenté part de la couverture commune. Les découvertes concurrentes sont créditées selon l’ordre de fusion.
3. Collecter les instantanés, enrichir les candidats, fusionner les couvertures et rafraîchir la carte. En parallèle, réserver si possible un créneau d’inférence. Le natif temporaire peut fournir du code et des états à explorer.
4. Distinguer épuisement, plateau, durée, interruption et erreur. Sauvegarder la file, terminer l’inférence applicable, produire rapports et PNG. Un plateau ne prouve pas l’exhaustivité.

### Travail réellement demandé

Références — `campaign.h`, `collect_movie`, `collect_deep`, construction des arguments dans `auto.c`, `stack_add_snapshot` et `stack_result` dans `stack.c`. Valeurs par défaut en trames invitées sauf mention contraire.

| Origine | Travail | Répétition et arrêt |
|---|---|---|
| Démarrage ordinaire sans reprise | 1 attract sans entrée, 1 fork, 4 séries rand, 1 splice si film compatible, 1 rejeu par film | 4 × 12 = 48 essais rand de démarrage possibles même sans gain, hors descendants, reprises et interruptions |
| Attract | Attendre démo, menu ou temporisation | Min. 36 000, stagnation 3 600, max. 216 000. Après film, min. 14 400 et stagnation 7 200 |
| Film | Rejeu complet, instantanés tous les 300, stagnation 43 200 | Métadonnées exclusivement TASVideos via tasdb. Séparer film, version de ROM et émulateur |
| Rand sur état | Nouvelles graines, entrées courtes et longues | 4 essais initiaux, continuer si le dernier gagne au moins 64 octets, plafond ordinaire 12. Réserve ciblée possible ensuite |
| Splice | Segments du TAS utilisés comme entrées aléatoires | Même politique de répétition des entrées selon la présence d’un état. Le libellé actuel « film » prête à confusion |
| Idle | Un état de film sur 16, un seul en parallèle | Min. 28 800, stagnation 18 000, max. 46 800 |
| Fork | Exploration déterministe depuis le démarrage ou un état admissible | Pas de répétition ordinaire. Stagnation 120 s murales, plafond temporel de campagne par fork à zéro |
| Scout | Exécutable temporaire, films ou états | Passes ordinaires de 60 s, grâce de 30 s, retour aux essais instrumentés après 8 passes sèches selon la branche de contrôle |

Rand et splice demandent un essai par enfant. Min. 900 avec film disponible, sinon 1 800 sur état ou 3 600 au démarrage. Stagnation 480, patience supplémentaire 1 320, max. 10 800. Instantané profond à partir de 32 octets de gain. Un démarrage peut réutiliser l’état initial préparé. Le total de campagne dépend de la file engendrée.

| Classe rand | Sur état avec TAS disponible | Sur état sans TAS |
|---|---|---|
| 0 | sans Start ni Select | idem avec marche |
| 1 | sans Start | sans Start |
| 2 | libre | marche sans Start |
| 3 | libre | libre |

Sur état, classe = first modulo 4. Au démarrage, classe = (first + pass) modulo 4, Start reste autorisé, la classe 0 exclut Select et les classes 0 et 2 marchent sans TAS. Vérifier les arguments réellement lancés pour chaque ligne. Les statistiques agrègent ces variantes sous rand.

### Choix, classement et éviction

- `stack_next` sert les films en priorité avec part nominale de 50 %, les forks à 25 % avec minimum un. Ces parts se relâchent sans concurrence. Le superviseur peut bloquer les forks selon RAM, disque, pression E/S, pauses et nombre de threads. Un premier scout peut dépasser les places libres.
- Hors cible, comparer d’abord les régions vierges, puis les autres candidats, enfin les reprises peu productives. À niveau égal, rendement estimé en octets par seconde CPU par technique, reprise et tranche de score. Correction régionale bornée entre 0,25 et 4, division par (1 + lancements/4) × (1 + 2 × actifs), puis par 4 sur version voisine. Départage par les 16 bits bas de la clé. Un lancement sur huit réserve une chance à la technique la moins servie.
- Ciblage des trous par blocs de 64 octets, secteurs de 1 Kio, rayon initial 512. Rafraîchir jusqu’à 1 024 candidats toutes les 10 s ou après inférence. Fréquence nominale 1/8, 1/4 puis 1/2 à 50 % et 20 % de contenu restant. Deux échecs par secteur, deux chances supplémentaires en fin de campagne, réouverture possible si l’état est nettement plus proche.
- Surplus CPU persistant, seuls les rand sont candidats. Pression RAM, score de victime = 8 hors film + 4 sans gain + 2 en pause + 1 pour un fork. Sacrifier le maximum, puis le plus gros pic RSS et le plus récent. La documentation du simple « dernier arrivé » dans campaign.h est incomplète. Le plafond RSS individuel suit une autre voie avec deux reprises de fork à file réduite. Distinguer encore la pression disque et les pauses E/S à 35 % avec reprise sous 15 %.
- Risques à tester en priorité — perte silencieuse si `stack_add` échoue lors de `stack_requeue`, coût des balayages jusqu’à 131 072 tâches, avantage au premier fichier fusionné, gain historique protégeant un worker devenu improductif. Ne jamais confondre une interruption avec un essai sec.

### Inférence et natif temporaire

La fermeture statique du noyau (`core_closure.c`) peut enrichir l’exploration. Les enfants de campagne reçoivent `--no-infer --no-spec`. L’inférence globale lance un processus à un job sur l’union sauvegardée, sans frontière ni rand.

| Déclencheur | Comportement observé dans le code |
|---|---|
| En cours | `DEEPEEL_INFER_EVERY` vaut 60 s par défaut, zéro désactive ce passage. Hors films seuls, révision modifiée, place CPU, RAM disponible au-delà de la réserve, des engagements et de 256 Mio + 16 × taille ROM, disque suffisant, sans hausse du swap ni forte pression E/S. Vidange avec ciblage possible avant échéance |
| Profil natif | Export privé par inférence pour les chemins indirects. Le build direct lit le répertoire de campagne |
| Fin | Arrêt du passage en cours puis nouvelle inférence si union non vide, sauf films seuls interrompus ou hors délai. Mesurer la latence après demande d’arrêt |
| Saturn EARLY | Direct. Pendant les films, 60 s sans progression surveillée. Sans film restant, condition de niveau immédiatement satisfaite. Le seuil déclaré de 1 000 trames est inactif, `attract_played` vaut toujours 1. La progression inclut données et flux |
| GB/GBC et NES LATE | Films terminés et stagnation selon `grown_t`, 300 s ou tiers du plateau si inférieur, surcharge `DEEPEEL_SCOUT_AFTER`. NES direct, GB par export |
| GBA FILMS | Compilation dès le début, films locaux éligibles, reconstruction au seuil 1 024, puis possibilité de passe tardive |

Vérifier l’activation CLI, le profil et l’exclusion du mode films seuls. Suivre `scout_build`, `scout_poll`, `scout_start`, `scout.log` et le répertoire scout. États actuels −1 indisponible, 0 en attente, 1 compilation, 2 prêt, 3 export. Reconstruction directe au seuil 20 000 de `found`. Vérifier l’unité par producteur avant toute comparaison. Le scout complète les workers instrumentés. La génération finale du portage est une opération distincte.

## Fenêtre, carte et communication

| Canal actuel | Point de vigilance | Cible |
|---|---|---|
| `core_screen.c` → `live_buffer.h` → `read_tile` | Dernière image en mémoire partagée, memfd Linux ou mapping Windows, verrou sans attente, fichier temporaire renommé en secours. Même image recopiée à chaque lecture réussie. La trame invitée peut repartir à zéro | Identité de tâche et génération, séquence de publication indépendante de la trame, dimensions et format validés. Autoriser la perte d’images intermédiaires |
| Fichier .st | Écriture au changement de phase ou au plus deux fois par seconde en régime stable. Ouverture à chaque dessin par worker | Bloc de télémétrie indépendant des pixels, disponible même sans rendu. Repli fichier à cadence bornée |
| `live_merge_main` | stat et date de modification puis fusion COV1 sous verrou des tâches. Pause de 40 ms après gros fichier. Coût et délai potentiellement cumulatifs | Notifications regroupées, séquence de delta, acquittement après fusion, resynchronisation complète à la reprise. Ne jamais perdre de couverture pour sauver une image |
| `map_render_main` | Réveil 200 ms, recalcul typiquement à la seconde si changement, sinon après 5 s ou changement de taille. Lecture de l’union sans le verrou de fusion. Le verrou de carte protège le résultat | Instantané immuable par révision pour chiffres et pixels. Compteurs par bloc, invalidation des seuls blocs modifiés |

Il n’existe donc pas un tube unique à accélérer. Mesurer séparément pixels, progression, couverture durable et commandes. Auditer les descripteurs memfd hérités au lancement des enfants suivants. Contrôler aussi les lectures de progress hors de live_claim, les arrêts par drapeaux volatile et la durée de vie des pointeurs de films après stack_compact. Ce sont des risques identifiés par lecture, à reproduire sous charge.

### Maquette cible

```text
ROM · durée · observé · connu · reste · gain/min      CPU · RAM · disque · pause
┌ Carte par banque ───────────────┐ ┌ TAS  32 % ─────┐ ┌ Rand sans Start ┐
│ zoom, sélection, plages         │ │ écran          │ │ écran           │
│ légende et octets par case      │ │ trame · cadence│ │ état · gain     │
└─────────────────────────────────┘ └────────────────┘ └─────────────────┘
File par technique · actifs / attente / terminés / repris · raison du blocage
Inférence · révision · prochain seuil        Natif · étape · gain depuis build
Journal repliable                            Détail sélectionné · jouer · page
```

- `union_stats` classe chaque octet selon une priorité. « connu » additionne code naturel, données, statique prouvé et transposition. « classé » ajoute forcé, suspects et remplissage. Afficher aussi le forcé actuellement absent de la légende chiffrée, l’inconnu et le dénominateur. Ne pas additionner des drapeaux bruts qui se chevauchent.
- `dp_canvas_covmap_width` et `dp_canvas_covmap` reproduisent le calcul de grille. Extraire une géométrie unique pour dessin, sélection et tests. La granularité est adaptative malgré CAMP_BLOCK_BYTES. Afficher la taille effective, les limites du dernier bloc et la provenance. Conserver les index ROM compacts.
- Tester 640×360, 800×600, 1280×720, 1920×1080, 4K, DPI 100/150/200 %, portrait et minimisation. Avec 0, 1, 4, 16, 64 et 96 workers, tailles mixtes, noms longs et changement de résolution, garantir accès à chaque tâche, aucune superposition, aucune déformation. En mode compact, basculer carte/grille, paginer, garder la sélection. Réserver la place des boutons dans la grille.

**Périmé sur `master` :** le tableau des déclencheurs ci-dessus (`EARLY` à 60 s, `LATE`) date de `514f5c3c`. Depuis, le natif
est construit dès qu'il y a du code et reconstruit quand la couverture grandit ; `LATE` n'existe plus. P6 part de cet état.

## Lots dans l’ordre de reprise

### P0 — Mesures et intégrité

- [x] Ajouter une trace JSONL optionnelle horodatée en temps monotone. Pour chaque lancement, noter identifiant persistant, parent, technique et variante, graine, état, région, score, motif du choix, coûts de démarrage, CPU, RSS, E/S, gain par classe, motif de fin et éventuelle remise en file. Enregistrer aussi les refus de lancement et les seuils.
- [x] Distinguer gain brut local, gain unique de l’union et doublons. Contrôler le dernier delta avant libération, SIGINT, arrêt forcé, file pleine, disque plein, reprise après écriture incomplète. Faire remonter tout échec d’ajout et différer sur disque si nécessaire. (Gain brut, unique et doublons : tracés à la fin de chaque tâche, champs `gross`, `gain`, `duplicates`. Disque plein : fait le 2026-12-31 pour les fichiers de reprise du noyau ; l’union de campagne vérifiait déjà ses écritures. Couverture d’enfant refusée ou écourtée : signalée dans le journal de campagne et la trace (`reject`) depuis le 2027-01-01.) (Vérifié le 2027-01-01 : SIGINT, enfant tué, pile pleine reportée sur disque, écriture impossible et reprise sont dans `campaign_accounting` ; ligne coupée et fichier de débordement disparu dans `stack_targets`.)
- [x] Sortie attendue sur fixture déterministe avec événements imposés — bilan des tâches réconcilié, union identique après reprise, aucune disparition silencieuse. Tester avec et sans fenêtre. Conserver les contrats de bornage et de spool de la norme, y compris --unbounded.

### P1 — Publication et concurrence

- [x] Versionner le bloc partagé (format versionné le 2027-01-01). Publier une séquence sous synchronisation interprocessus, séparer vie du worker et cadence vidéo. Copier seulement une publication nouvelle. Ne jamais attendre le GPU sous le verrou. Invalider le cache au changement de génération, signaler attente, pause ou image ancienne. (Fait le 2026-12-31 : numéro de publication et copie des seules publications nouvelles ; attente et image figée signalées dans la légende, « wait » et « still Ns » après 3 s ; Le 2027-01-01 : une tâche suspendue par la campagne est légendée « paused » ; « still Ns » ne désigne plus qu'un enfant vivant dont l'image n'avance pas.) (Vérifié dans le code le 2027-01-01 : l’image est copiée puis le bloc rendu avant tout dessin ; la copie gardée est liée au bloc et au pid, donc abandonnée à la génération suivante.)
- [ ] Remplacer les parcours de toute la file par une liste stable des actifs et des compteurs tenus aux transitions. Sortir les E/S longues du verrou des tâches après capture de l’identité. Réconcilier la révision finale avec le fichier complet. (Mesuré le 2027-01-01 sur une campagne de 90 s : les parcours de la file n’apparaissent pas au profil ; les postes du superviseur étaient les fusions, `sscanf` et `deflate`, traités, et le pas de supervision médian passe de 38 à 18 ms.) (Nouvelle mesure le 2027-01-01, campagne Mega Drive de 40 s : le superviseur n'attend jamais le verrou des tâches (`wait_tasks` 0 ms sur 30 pas), les fusions sous verrou durent 0,08 ms en médiane et 1 ms au pire. La liste des actifs et les compteurs ne sont pas faits : aucun gain à en attendre sur ces chiffres ; décision à prendre avant tout remaniement.) (2027-01-02, grandes files, `stack.c` seul sur cette machine : à 100 / 1 000 / 10 000 / 100 000 éléments, `stack_next` coûte 0,002 / 0,02 / 0,23 / 3,6 à 4,7 ms par lancement, un parcours simple 0,0001 / 0,0007 / 0,023 / 0,28 ms et `stack_save` 2 / 5 / 12 / 56 ms. La capacité monte à 131 072 tâches, mais la plus grosse pile de campagne réelle trouvée pèse 725 Ko, de l'ordre de 10 000 éléments, où un choix coûte 0,2 ms face à un enfant qui tourne des secondes. Les deux autres points sont en place : `stack_save` et la sauvegarde de l'union tournent dans un processus fils, hors du verrou ; la fin d'un enfant crédite ses deux fichiers complets avant de libérer la tâche. Liste des actifs et compteurs écartés sur ces chiffres ; case laissée ouverte puisqu'ils ne sont pas faits. À reprendre si une campagne dépasse 100 000 éléments.)
- [x] Tester sur publications répétées, redémarrage au même emplacement, écrivain tué, taille invalide, repli sans memfd et lecteur lent (publications répétées entre processus, écrivain tué et taille invalide : `live_buffer`, 2027-01-01 ; ASan/UBSan et TSan passés sur ce test le même jour ; campagne Mega Drive courte sous TSan (`-DDP_MACHINES=2`, sans quoi le `.bss` des instances GB empêche l’édition de liens) : courses du rendu de carte sur l’union et son drapeau d’arrêt corrigées ; restent, assumées, les lectures d’affichage de l’union pendant les fusions vectorisées, la lecture des drapeaux par le fil moniteur des workers et un ordre de verrous interne à SDL ; redémarrage au même emplacement, lecteur lent et absence de bloc ajoutés au test. Repli par fichier d’image vérifié en campagne avec `DEEPEEL_NO_SHM=1`, capture de la grille à l’appui). Contrôler avec sanitizers les accès entre threads et par test multiprocessus les séquences partagées. Sortie — aucun mélange de générations, aucun transfert répété pour une séquence inchangée.

### P2 — Scène commune et géométrie

- [x] Réunir Play et la grille de campagne dans la même fenêtre. Centraliser la création SDL et proposer le pilote Vulkan pour toutes les vues.
- [x] Réunir les boucles restantes de watch, mapwin, libretro et du banc, avec un seul routage des événements et une seule table des actions. (2027-01-01 : watch, banc, mapwin, fbwatch, libretro et la grille passent leurs évènements à `dp_sdl_action` de `sdl_window.h` — Échap, q ou fermeture ; F11 ou Alt+Entrée pour le plein écran. Essais sans écran : le plein écran n'a pas été regardé sur un vrai affichage.)

- [x] Extraire modèle de vue, calcul de rectangles, textes et commandes de dessin de auto.c. Garder un seul propriétaire SDL pour événements, clavier, manettes, plein écran, filtres, instantané et rejeu. Garder la sortie sans interface. (2027-01-01 : calcul de la grille et temporisation des colonnes sortis dans `view_grid.c`, testés par `view_grid` sur tailles de fenêtre, d’image, de ROM et nombres de tuiles. Restent textes et commandes de dessin.) (Fait le 2027-01-02 : modèle de vue, statistiques de l’union, fil de rendu de la carte, grille, tuiles, carte au survol et dessin de Play sont dans `camp_view.c` ; `auto.c` n’appelle ni SDL ni le canevas, et ne garde que les événements. Voir le relevé de fin.)
- [x] Calculer la grille à partir de la surface physique et du contenu visible, stabiliser les emplacements par identité et réduire après temporisation. Séparer cadence du texte, de la carte et des images. Ajouter navigation au clavier, survol, détail épinglé, légende accessible sans dépendre de la couleur. (2027-01-01 : navigation au clavier faite — flèches ou Tab choisissent une tuile, la ligne de survol suit, Entrée ouvre Play. Grille calculée sur la surface, emplacements stables et réduction temporisée en place ; carte rendue dans son fil. Détail d'un carré de la carte en toutes lettres au survol, épinglé au clic, qui se passe des couleurs. Restent la cadence séparée du texte et l'épinglage au clavier.) (Épinglage au clavier : Page précédente/suivante parcourent les carrés de la carte, vérifié par script et capture le 2027-01-01.) (Cadence du texte faite le 2027-01-01 : les images suivent le pas de la fenêtre (33 ms), les légendes des tuiles et la ligne de chiffres sous la carte ne changent que toutes les 250 ms (`CAMP_TEXT_MS`), tout de suite si la tuile passe à une autre tâche ; survol et détail de carte restent immédiats. La carte est rendue dans son fil. Test `view_grid`.)
- [x] Sortie — tests de rectangles et de coordonnées inverses sur toute la matrice, lecture de la dernière banque partielle, statistiques de carte et rapport accordées sur la même révision. (2027-01-01 : `covmap_rects` couvre la carte — 10 tailles de ROM dont banque partielle × 7 cases, rectangles dans la case, largeur annoncée, dernier octet dessiné — et a trouvé le débordement des grandes ROM dans les petites cases, corrigé. Coordonnées inverses couvertes par le même test (`dp_canvas_covmap_hit`). Reste l’accord de révision avec le rapport.) (2027-01-01 : après un rapport réécrit pour les octets du joueur, la carte PNG est réécrite depuis la même union ; elle restait sur la révision précédente.)

#### P2c et P2d — Play et prise en main

- [x] Basculer depuis une tuile vers une session humaine indépendante sur le dernier état disponible ou l’état de départ. Conserver la campagne et fusionner les découvertes du joueur.
- [x] Indiquer avant le clic l’état disponible et son âge. (Fait le 2026-12-31 au survol d’une tuile, affichage vérifié sur capture le 2027-01-01.) Vérifier ROM, version de machine, BIOS, profil, périphériques et origine de l’état. Filtrer la navigation globale et inclure les états du disque de débordement. Autoriser des branches différentes de même trame. (2027-01-01 : la navigation entre instantanés saute ceux d’une autre version de ROM, comme le clic le faisait déjà. Restent : version de machine, BIOS, profil, périphériques et états du débordement.) (2027-01-01 : BIOS, profil, options de machine et périphériques vérifiés avant ouverture et dans la navigation, débordement inclus ; voir le relevé en fin de fichier. La case reste ouverte : aucune machine ne déclare de version de format d’état, une autre version de deepeel est seulement annoncée, et la navigation n’atteint pas toutes les branches d’une même trame.) (Terminé le 2027-01-01 : chaque plateforme déclare le format de ses états (`DpPlatInfo.state_format`, écrit dans la description ; à augmenter quand un ancien état se chargerait mal, le chargeur vérifiant toujours la taille), un autre format est refusé ; Maj+Page précédente/suivante ou Maj+clic sur les flèches parcourent aussi les branches d’une même trame ; la liste écarte les états d’autres périphériques dès que la machine du joueur a publié les siens et inclut les instantanés `.png`. Tests `play_state_id` et `play_view`.)
- [x] Demander au worker un état frais à la prochaine limite de trame sûre. Conserver l’identité de la trame demandée et celle réellement obtenue. Prévoir annulation, expiration, fin du worker et état incompatible. En cas d’indisponibilité, proposer explicitement le dernier état compatible. Ne pas injecter les entrées humaines dans le rejeu de référence. (2027-01-01 : un clic sur une session qui publie ses images demande l’état à la prochaine image, sur son chemin naturel ; identité de la trame obtenue affichée, expiration à 2 s, repli annoncé sur le dernier état. Essayé par script sur Mega Drive : Play part du fichier demandé. Restent : trame demandée conservée, état incompatible, fourches sans image.) (2027-01-01 : la trame montrée au clic est conservée ; une session reprise sur un état plus ancien affiche les deux.) (Terminé le 2027-01-01 : l’état frais reçu est vérifié avant ouverture, refusé il laisse la place au dernier état ; un clic sur une session qui suit des fourches le dit et prend le dernier état. Les deux cas, que l’on ne peut pas provoquer à volonté, sont forcés par `DEEPEEL_TEST_ASK` dans `play_state_id`.)
- [x] Conserver le masque des entrées, les changements de périphérique et la cadence réelle du profil. Référence fixe de 60 Hz remplacée le 2026-12-31 (`frame_ns` par machine ; PAL fait pour SNES, à faire ailleurs). Distinguer vitesse invitée et fréquence de présentation. (Hors SNES, les cœurs n’émulent que le NTSC : 60 Hz est juste pour ce qu’ils calculent ; le PAL demande d’abord le timing PAL dans le cœur. Hors focus le masque vaut 0 ; débranchement et rebranchement d’une manette essayés avec une manette virtuelle dans `play_view`, 2027-01-01. La perte de focus elle-même n’est pas simulée.) Neutraliser les touches à la perte de focus, tester déconnexion et reconnexion. (Terminé le 2027-01-01 : perte de focus essayée dans `play_view` — bouton de manette virtuelle tenu, le clavier passe à une autre fenêtre, le masque retombe à 0. Le PAL des autres cœurs relève de leur timing, pas de cette fenêtre.)
- [x] Accuser réception de F5 et F9 après réussite de la machine (2026-12-31 : « saved » / « not saved », « loaded » / « load failed »). Signaler les erreurs, conserver la sauvegarde précédente si l’écriture échoue. Ajouter pause, avance d’une trame, retour à l’état initial et enregistrement/rejeu générique. (Pause P et avance d’une trame N faites le 2026-12-31 ; retour à la mise sous tension par Origine fait aussi ; rejeu R de la session en cours fait le 2026-12-31 — manettes par numéro de trame depuis le lancement ou le dernier chargement ; écrit dans `play/session.rec` depuis le 2027-01-01, précédent gardé en `.prev`, relu avec `DEEPEEL_PLAY_REPLAY=fichier`.)
- [x] Tester que la session humaine peut fournir des états productifs à la pile sans transformer une origine forcée en preuve naturelle. Refaire le bilan final si le joueur continue après l’arrêt des workers. (2027-01-01 : rapport refait si le joueur a ajouté des octets ; une sauvegarde rapide F5 entre dans la pile comme état de départ — tirages et fourches —, la session partant d’états naturels et tournant avec `--observe`. Aucun des deux essayé avec un joueur réel. Essai automatisé du même jour, par `DEEPEEL_CAMPAIGN_SCRIPT` (`10 tile 0`, `16 key F5`, `22 key Escape`) : Play s’ouvre, F5, l’état entre dans la pile, des lancements en partent, Play se referme et la campagne finit. Restent non essayés le bilan refait et le gain apporté par des entrées humaines.) (2027-01-02 : les deux essayés par rejeu de manette, voir le relevé « joueur » en fin de plan.)

### P3 — Composition Vulkan complète dans le superviseur

- [x] Soumettre directement les rectangles, les glyphes et les textures de la grille et de Play au moteur de rendu, avec sélection de Vulkan si le pilote est disponible.
- [x] Mesurer le chemin actuel. Les éléments suivants décrivent la cible technique, à adapter aux résultats de la session 11. (2027-01-01, repli logiciel seulement — pilote vidéo factice, campagne Mega Drive de 40 s, trace `DEEPEEL_CAMPAIGN_TRACE` : `draw_grid` médiane 3,5 ms, 95e centile 5,2 ms ; `present` 1,4 et 2,2 ms ; envoi de texture 0,56 ms pour 2,5 Mo. Soit environ 23 % d’un cœur pour le fil de l’interface. Le chemin direct sur GPU réel n’est pas mesuré.) (GPU mesuré le 2027-01-01 sur la Radeon, sans écran (`SDL_VIDEODRIVER=offscreen`, donc sans présentation à un affichage), même campagne Mega Drive de 40 s que le repli logiciel : `draw_grid` médiane 6,4 ms contre 6,3 ms, envoi 0,90 contre 0,31 ms, `present` 0,24 contre 0,72 ms, 0,68 Mo envoyés par image contre 2,7 Mo. La machine faisait tourner la campagne : comparer les deux rendus entre eux, pas avec le relevé précédent.)

- [x] Ajouter une option de construction indépendante des compositeurs GBA et Saturn. SDL gère fenêtre et entrées, Vulkan gère surface, swapchain, composition et présentation. Choix automatique ou explicite, diagnostic de repli logiciel, compilation sans SDK et sans GUI. Conserver le rendu logiciel de la même scène comme oracle. (Fait le 2027-01-01 : `-DBUILD_WINDOW_VULKAN=OFF`, indépendante des compositeurs GBA et Saturn ; choix automatique, ou explicite par `SDL_RENDER_DRIVER` ; repli annoncé avec sa raison. Aucun SDK requis : surface et swapchain sont celles du moteur de rendu SDL. Sans GPU, la fenêtre montre directement le canevas CPU, qui sert d'oracle à `live_gpu`. Fichiers touchés compilés avec `-DBUILD_GUI=OFF`.)
- [x] Créer une texture par écran visible et génération. Charger uniquement les nouvelles images depuis une zone de transfert persistante en anneau. Grouper copies et barrières, recycler après signal de fin GPU. Éviter les attentes globales par trame. Préserver ordre des canaux ARGB, pitch, ratio, zoom entier et moyenne en réduction. Réallouer seulement les textures dont le format ou la taille change. (Fait le 2027-01-01 : une texture par tuile visible, recréée seulement si sa taille change, envoyée seulement si son image change ; réduction par la même moyenne que le canevas CPU, zoom entier exact (arrondi corrigé côté CPU). Anneau de transfert, barrières et recyclage sont ceux du moteur de rendu SDL, non réécrits. Test `live_gpu` : pixels égaux au canevas CPU, nombre d'envois.)
- [x] Composer directement les tuiles sur le GPU avec rectangles de découpe. Dessiner carte par instances de blocs, palette commune, texte par atlas de la police existante, fonds, boutons, sélection et journal dans la même scène. Aucun canevas CPU pleine fenêtre en régime Vulkan. Lecture GPU vers CPU sur demande d’instantané uniquement. (Fait le 2027-01-01 : rectangles et texte (atlas de la police) partent en lots de quadrilatères, sans canevas CPU pleine fenêtre sous Vulkan ; relecture à la demande seulement. Choix retenu : la carte reste dessinée dans son fil et envoyée comme une texture quand elle change, au lieu de milliers de blocs redessinés à chaque image. Le mode de dessin par lots de SDL était désactivé par le choix explicite du pilote : rétabli, la scène d'essai passe de 550 à 3 ms par image.)
- [x] Les machines continuent à produire leurs écrans par leur chemin habituel. Le rendu Vulkan de la grille couvre tous les workers, y compris ceux qui émulent la vidéo sur CPU. Étudier ensuite le partage d’images GPU entre processus uniquement pour les producteurs compatibles et si les transferts dominent. Vérifier même périphérique, synchronisation, durée de vie, repli mémoire et sortie brutale. Aucun contexte Vulkan imposé par worker. (2027-01-01 : la composition ne dépend pas de la façon dont un worker produit son image. Partage d'images GPU entre processus non retenu : sur 14 écrans qui changent tous, l'envoi coûte environ 2 ms sur 3,4 ms par image, soit peu devant les 33 ms du pas de la fenêtre.)
- [ ] Tester validation Vulkan, changement d’écran et de DPI, swapchain périmée, minimisation, perte de périphérique, fermeture sous charge et lecture interactive. Sortie — zéro erreur de validation, aucune allocation par trame en régime stable, coûts CPU et volumes transférés mesurés face au logiciel. Pour toute divergence utiliser `deepeel desync` avec référence, étendre son diagnostic générique si nécessaire. (2027-01-01 : fait sans écran sur lavapipe avec la couche de validation, zéro message — redimensionnement, minimisation, masquage, fermeture pendant le dessin, relecture, perte de périphérique simulée (les textures sont refaites) ; coûts et volumes au relevé « Mesurer le chemin actuel ». Restent, faute d'écran : changement d'écran et de DPI, swapchain périmée et vraie perte de périphérique sur un affichage réel ; l'absence d'allocation par trame n'est vérifiée que pour les textures.) (2027-01-02 : test `live_vulkan` — vraie swapchain X11 sous Xvfb, lavapipe, couche de validation et couche d'essai `tests/vk_probe` qui compte les objets créés et injecte les fautes. 300 images inchangées : 0 objet Vulkan. 300 images changeantes (876 textures envoyées) : 876 tampons et 876 allocations, soit le tampon de transfert que SDL crée pour chaque envoi, aucun autre objet ; 17 à 19 µs par image en création, sans gain à attendre d'un rendu Vulkan direct sur ce point, donc consigné et non réécrit. Une swapchain périmée signalée à l'acquisition est refaite ; un « périmé » rendu seulement par la présentation est ignoré par SDL jusqu'à l'acquisition suivante. Défaut trouvé et corrigé : après une perte de périphérique, SDL 3.4 en crée un nouveau et détruire une texture ancienne avec des dessins en attente plantait ; `livewin.c` refait maintenant tout le moteur de rendu avant le dessin suivant. Les messages de validation apparus pendant la perte injectée (`vkEndCommandBuffer-00059`, `vkQueueSubmit-00071` et `-03238`) viennent de SDL et de l'injection ; aucun avant. La case reste ouverte : manquent un écran réel (changement d'écran, changement de DPI et mise à l'échelle fractionnaire sous Wayland, que Xvfb refuse de simuler), une vraie perte de périphérique sur un GPU matériel, et le critère « aucune allocation par trame » n'est pas atteint pour les images changeantes avec le moteur de rendu de SDL.)

### P4 — Ordonnancement et éviction

- [x] Partager les restrictions de démarrage entre choix, tour d’équité et calcul de concurrence des forks. Régression reproduite au huitième lancement.
- [x] Terminer l’unification du prédicat d’admissibilité, notamment idle déjà actif et travail réservé (prédicat unique `startable` et cas idle au plafond corrigé le 2027-01-01 ; simulation à 1, 2, 8 et 32 places dans `stack_targets`, 20 000 piles tirées au hasard, le même jour). Simuler 1, 2, 8 et 32 places, tous les candidats bloqués sauf un, films longs et forte pression. Distinguer capacité demandée, effective et auxiliaires.
- [x] Comparer à la politique actuelle une estimation par variante du gain unique par seconde CPU avec coût de restauration, bonus d’incertitude et vieillissement. Maintenir une part d’exploration et la diversité régionale. Publier les facteurs du score sur la tâche sélectionnée. (Facteurs publiés dans la trace de lancement le 2027-01-01 : `rate`, `region_gain`, `priority` ; reste l'estimation par variante à comparer.) (2027-01-02, comparaison faite : variante `DEEPEEL_SCORE=vieillissement,bonus`, essayée à `0.98,0.5` — chaque résultat atténue d'abord ce que son espèce (technique, rejeu, ordre de grandeur) avait mesuré, et une espèce peu mesurée voit son taux relevé ; le gain compté est l'apport unique à l'union, le temps CPU de l'enfant comprend la restauration, le tour d'équité et le facteur régional sont inchangés ; `bonus` est publié avec les autres facteurs dans la trace. Mêmes conditions que la comparaison d'inférence ci-dessous, témoin = colonne « fixe 60 s » : PCE 243 632 et 243 643 octets contre 243 635 et 243 643 ; SNES 305 064 et 306 404 contre 300 991 et 304 978. Pas de gain établi au-delà du bruit (deux ROMs, deux répétitions, 180 s) : politique inchangée, variante gardée pour des budgets plus longs.)
- [x] Comparer pause, sauvegarde puis reprise et arrêt forcé selon mémoire récupérable, gain récent et coût de redémarrage. Éviter l’alternance éviction/relance. Tester pression simulée RAM, swap, E/S et disque, sans saturer la machine hôte. Sortie — aucun créneau vide pour une tâche admissible, aucune famine sur scénario borné, aucune perte de file. (2027-01-01 : pression RAM simulée par `DEEPEEL_LOW_MEM_FILE` dans `campaign_accounting` — un créneau repris, aucune tâche perdue ; disque non inscriptible déjà couvert. Restent : swap et E/S simulés, comparaison pause/arrêt. La pause sur E/S garde toujours une fourche active : il faut une fixture qui en lance deux à la fois pour l’essayer.) (Le 2027-01-01 : les fixtures actuelles ne lancent qu'une fourche à la fois, même avec `--unbounded` ; la pause sur E/S n'a donc toujours pas de test. Il faut d'abord une fixture à deux fourches simultanées, puis des commandes d'essai pour la pression E/S et le swap.) (Fait le 2027-01-02 : « P2 : pression mémoire, swap, E/S et disque simulés ».)

### P5 — Expériences de runs

Introduire chaque variante derrière une option, avec graine stable, limites, coût et origine persistés. Vérifier d’abord les mécanismes déjà disponibles dans le noyau. Comparer à budget CPU et mural égal.

| Expérience | Hypothèse et protocole | Critère utile |
|---|---|---|
| Préfixe TAS perturbé | Depuis le même état, décaler, relâcher ou prolonger une entrée de 1, 2, 4 ou 8 trames puis reprendre le film | Nouvelles branches naturelles par rapport au splice |
| Séquences de menu | Alterner silence, impulsion Start, confirmation, retour et direction maintenue selon les commandes déclarées | Nouveaux états et code au-delà de l’intro face au rand libre |
| Attente puis action | Doubler progressivement le délai avant une entrée, rejouer depuis un même état | Couverture supplémentaire face à idle et rand sans Start |
| Mutation guidée | Garder les séquences courtes qui atteignent un accès rare ou une nouvelle région, minimiser puis muter | Gain reproduit par rejeu naturel, coût du corpus compris |
| Conversion de fork | Repartir avant une branche forcée et chercher des entrées qui réalisent naturellement l’autre issue | Octets forcés convertis en naturels, sans promotion automatique |
| Budget adaptatif | Comparer les 48 essais initiaux possibles à une allocation par lots avec minimum par variante et réouverture après nouveau contexte | Temps au premier gain, couverture finale et diversité |

### P6 — Inférence et natif pilotés par les mesures

- [x] Tracer révision d’entrée et de sortie, temps d’attente, motifs de refus, durée CPU, pic RSS et nouvelles cibles effectivement exploitées. (Évènements `inference` de la trace depuis le 2027-01-01 : révision d'entrée et de sortie, durée, CPU, pic RSS, octets ajoutés ; motifs de refus et durée d'attente d'une inférence due ajoutés le même jour ; cibles exploitées : évènement `target` (octet visé, restes du secteur avant et après, `used`) ; reste la comparaison.) Comparer le délai fixe à un seuil de nouvelles observations avec délai maximal et passage de vidange. Ne pas relancer sur les seuls résultats de l’inférence précédente. (2027-01-02, comparaison faite : variante `DEEPEEL_INFER_NEW=octets[,délai max]` — due après tant de nouvelles observations fusionnées, au plus toutes les 10 s, au plus tard après le délai ; la vidange est inchangée et ce qu'une inférence publie n'avance pas la révision. Témoin : délai fixe de 60 s. 180 s par passage, sans natif ni film ni fenêtre, deux répétitions, machine partagée (charge 8 à 20), ROMs hors dépôt ; chiffres observés par l'outil, refaits après la correction de `start.state` (un premier relevé tournait bridé, il est retiré). Colonnes : inférences en cours de route, puis octets observés à la fin.

| ROM | fixe 60 s | seuil 2 000, 120 s | seuil 20 000, 120 s |
|---|---|---|---|
| PCE 1 Mo | 3 et 4 / 243 635 et 243 643 | 2 et 7 / 243 635 et 243 643 | 4 et 7 / 241 644 et 243 643 |
| SNES 2 Mo | 3 et 3 / 300 991 et 304 978 | 12 et 12 / 305 014 et 304 955 | 6 et 6 / 304 427 et 304 089 |

L'inférence coûte 0,3 à 2 s de CPU pour 500 à 1 500 s consommées par les enfants (moins de 0,2 %). Le seuil ne change pas la couverture au-delà du bruit. Politique inchangée.)

- [x] Pour EARLY, comparer la règle actuelle à 1 000 trames suivies d’un plateau, avec progression indépendante de l’écran et délai de secours explicite. Pour LATE et FILMS, mesurer durée du build, coût des états, vitesse réelle et gain marginal. Conserver la politique actuelle comme témoin. (2027-01-02, mesuré. `LATE` n'existe plus dans le code. Variante `DEEPEEL_SCOUT_PLATEAU=trames,calme,secours`, essayée à `1000,10,90` ; les trames viennent des enfants par le tampon partagé, dessiné même sans fenêtre. Témoin : premier build dès 15 s. 180 s par passage, deux répétitions, sans film ni fenêtre, machine chargée (10 à 18). Colonnes : octets observés / instant du premier build / CPU des passages natifs.

| ROM | règle actuelle | plateau |
|---|---|---|
| PCE 1 Mo | 243 618 et 243 610 / 16 et 15 s / 909 et 904 s | 250 770 et 248 266 / 91 s / 1 et 2 s |
| SNES 2 Mo | 304 330 et 302 930 / 15 s / 506 et 742 s | 304 098 et 304 027 / 90 s / 58 et 1 s |

Le plateau n'est jamais atteint (le code ne reste pas 10 s sans grandir) : c'est le secours de 90 s qui déclenche, la variante revient donc à retarder le build. Elle gagne 2 à 3 % sur PCE, rien sur SNES ; politique inchangée sur ce seul échantillon. Coût des builds : 30 à 97 s de CPU par campagne (un ou deux builds).

`FILMS` (GBA, Zelda 8 Mo, films téléchargés par la campagne, 240 s) : sans build 398 149 et 285 173 octets, avec 496 653 et 531 673 (+25 % et +86 %, charge 19 à 28). Build : 18 à 19 s de CPU. Vitesse réelle : le natif finit un film en 93 à 175 s, aucun film interprété ne finit en 240 s. États : 302 au dernier passage, 102 Ko en moyenne ; leur temps d'écriture n'est pas isolé. Politique inchangée.)

- [x] Estimer l’amortissement par le temps instrumenté économisé sur le travail restant moins compilation et échanges. Tester le build en arrière-plan avec conservation du dernier binaire valide, signature ROM/profil/options/révision, publication atomique et reprise instrumentée sur erreur. Ne jamais laisser un build empêcher la fin de campagne. (2027-01-01 : le dernier binaire valide est conservé. La copie `<sortie>/scout.good`, publiée par renommage hors de l’arbre que chaque reconstruction vide, sert aux scouts ; auparavant une reconstruction ratée ou arrêtée ne laissait aucun binaire. Essayé sur Game Boy. Restent : signature ROM/profil/options/révision et estimation de l’amortissement.) (0.632.0, même jour : binaire signé et réutilisé à la reprise, refus motivés ; estimation affichée et tracée, sans changer la politique — test `scout_reuse`.)
- [x] Sortie — chronologies testées avec films absents, terminés ou interrompus, écran absent, échec de compilation, scout sec, nouvelles découvertes et arrêt pendant export. Respecter les [deux](../RECOMPILATION-MODELE-SATURN.fr.md) [modèles](../RECOMPILATION-PORTAGE.fr.md) et les étapes propres à chaque plateforme. (2027-01-01, essais Game Boy sans film : échec de construction forcé — la campagne continue en instrumenté et se termine, code 0 ; arrêt à la limite de temps pendant une reconstruction — terminée proprement. Scout sec : retour aux tirages instrumentés après 8 passes, observé. Test `campaign_timelines` (Game Boy) : sans film ni écran, échec de compilation, arrêt pendant l’export puis reprise. 2027-01-02 : films terminés et interrompus, scout sec et nouvelles découvertes couverts, voir le relevé « chronologies » en fin de plan.)

## Manques relevés à la relecture (28 décembre 2026)

Relecture du code, sans essai de campagne. Ces points complètent les lots ; ils ne les remplacent pas.

| Manque | Constat | À faire, et où |
|---|---|---|
| **Natif temporaire sur huit profils** | Sur `master`, `.scout` vaut `EARLY` pour Saturn, GB, GBC, NES, NGP et les deux profils Sega 8 bits, `FILMS` pour GBA (correction : une première version de cette ligne, lue sur un dépôt local en retard, en annonçait cinq). Mega Drive, PC Engine, SNES, Neo Geo, WonderSwan, Vectrex et les autres n'en ont pas, alors qu'ils ont un projet natif. | Lot **P6bis**, avant P5 : un profil par session, natif dès la première couverture utile. Une impossibilité s'écrit avec sa raison. |
| Justesse du natif temporaire | P6 mesure le coût et le gain, pas la fidélité. Une couverture venue d'un binaire qui diverge serait créditée comme observée. | Avant de fusionner : empreintes égales à l'instrumenté sur un même rejeu ; divergence traquée avec `deepeel desync`, et apport écarté tant qu'elle reste. Les films TAS se rejouent aussi en natif, sans être adaptés. |
| File plafonnée même avec `--unbounded` | Fait (P0, `55a2a39e`) : avec `--unbounded`, un ajout au-delà du plafond va dans `<pile>.overflow` et revient quand la place se libère ; `stack_targets` couvre le refus sans fichier et le report. Vérifié à la relecture du 2027-01-01. | — |
| Témoin de couverture | P4 et P5 comparent « à la politique actuelle », sans corpus ni relevé de départ. | Dès la session 01 : fixtures multi-banques et budgets fixes, octets uniques par seconde CPU enregistrés comme référence. |
| Mémoire | La RAM est la ressource limite. Le protocole ne donne pas de plafond pour les essais, et les commandes proposent `-j4`. | Plafonner chaque campagne d'essai, consigner le pic RSS total, compiler en `-j1` si la machine est déjà chargée. |
| Autres systèmes | `live_buffer.h` a une branche Windows ; aucune étape ne la construit ni ne la teste. | Préciser en P1 : testé, ou déclaré non vérifié. |
| Texte périmé | « Disposition constatée avant les premiers correctifs » décrit l'ancien état dans le corps du plan. | La déplacer dans l'historique à la prochaine session. |

**Suivi (sessions 01 et 02).** Report sur disque et total des refus : faits. Témoin de couverture : relevé. Plafond mémoire des essais : fait dans le banc. Texte périmé : déplacé dans l’historique. Le code décrit ci-dessous est désormais commité.

**État du code au moment de la relecture.** Les changements décrits dans « Point d'arrêt avant les sessions
numérotées » (`sdl_window.h`, `test_play_view.c`, `livewin.c`, `auto.c`…) ne sont pas commités : ils n'existent que
dans le dépôt de travail local, pas sur `master`. Les cases cochées de P2 et P3 ne valent donc que pour cet arbre.
Les commiter est la condition pour confier une session à un autre exécutant.

**Ordre conseillé.** P0 (intégrité de la couverture) ; P6bis et la justesse du natif ; P1 (concurrence) ; P4 et P5 ;
puis P2 et P3 (fenêtre et Vulkan). Le tableau actuel place cinq sessions d'interface avant tout travail sur la
couverture, qui est le but de la campagne.

## Validation et historique

Sur fixtures générées, comparer petite ROM, banques multiples, états volumineux, avec et sans film, avec et sans reprise. Pour les essais réels autorisés, garder ROM hors dépôt et captures dans output/. Fixer versions, graines et budgets, répéter au moins cinq fois, rapporter médiane et dispersion. Mesurer octets naturels et données uniques à temps égal, forcé séparé, temps au premier gain, délai de publication p50/p95, temps CPU du superviseur, pics RSS, E/S et octets transférés au GPU. Comparer sans interface, logiciel et Vulkan. Refuser toute promotion qui masque une perte de couverture ou une régression de fidélité.

```sh
cmake --build build --target deepeel fixtures test_stack_targets test_live_buffer test_play_view test_map_png -j1
ctest --test-dir build -j1 -R '^(stack_targets|campaign_accounting|campaign_fixtures|live_buffer|map_png|maprender_cv|mapwin_cli|mapwin_kernel|watch_kernel|watch_kernel_gb|play_view)$' --output-on-failure
ctest --test-dir build --output-on-failure
```

### Avant les premiers correctifs (texte déplacé du corps du plan)

`src/gui/livewin.c` adapte la taille au bureau puis au redimensionnement stabilisé. `draw_live` vise 33 ms, crée un canevas CPU et SDL transfère la texture entière. La carte à gauche réserve au moins 400 px en largeur et 220 px de texte, dont dix lignes de journal. À droite, remplissage vertical, 64 tuiles maximum, ratio de la première image ou 160 × 144, 32 px de légende si un film est présent, sinon 13. Le rendu préserve le ratio propre à chaque image. La recherche de taille peut s’arrêter à 48 px sans que tout tienne. Le maximum historique des emplacements ne redescend pas malgré la temporisation de 30 s. Un ancien écran peut rester visible avec un nouveau titre. Le lecteur interactif possédait sa propre fenêtre pwin. Les changements apportés depuis ce relevé figurent dans l’historique.

### 2026-12-28 — Premier passage

Légendes bornées à la cellule, trois balayages de préparation réunis en un. Le placement des workers et le calcul des phases parcourent encore la pile. Test stack_targets en échec avant correction du tour d’équité, vert après. Aucun changement de seuil, de transport ou de moteur graphique à ce stade.

Compilation de deepeel réussie. Les sept tests ciblés ci-dessus passent en 91,63 s. Suite intégrale, inspection visuelle et mesures GPU à effectuer.

### 2026-12-28 — Point d’arrêt avant les sessions numérotées

**Changements présents dans l’arbre de travail** — La création de fenêtre et le choix du moteur passent par `src/gui/sdl_window.h`. Le pilote Vulkan est sélectionné s’il est exposé par SDL et si aucun autre pilote n’a été demandé. Les installations SDL2 classiques peuvent ne pas le fournir. Le test a utilisé SDL2-compat, Xvfb et Vulkan logiciel. Aucune mesure sur GPU physique.

La grille et Play passent par `dp_livewin_canvas`. Le texte est soumis par lots de rectangles, les images des workers par textures réutilisées. Le rendu de la carte est préparé sur CPU dans son thread, puis transféré comme texture. Le mode de capture DEEPEEL_LIVE_DUMP conserve le canevas logiciel. Les transferts de textures inchangées restent à éliminer. Les boucles d’événements de watch et de mapwin sont encore distinctes.

Play réutilise la fenêtre, le transport vidéo des workers et le son commun à watch. La boucle demande un délai de 16 ms en jeu et 33 ms en grille. Ces valeurs ne garantissent pas la cadence. Les entrées et le retour sont disponibles même avant la première image. Le bouton triangulaire démarre à zéro. Un clic sur une tuile active de la même ROM reprend son dernier instantané disponible ou son état de départ. L’absence d’état est indiquée dans le journal. Ce mécanisme ne garantit pas la trame exacte du clic.

Le bandeau indique le natif temporaire, la durée de compilation, l’inférence et l’attente mémoire. Le titre de Play relaie le statut. L’export PNG périodique rejoint le processus de sauvegarde sur les systèmes utilisant fork. La supervision et les événements de la campagne partagent encore un thread. Les gels possibles lors des traitements longs restent à quantifier. La construction finale du portage et l’inférence de clôture restent à intégrer à l’affichage.

**Contrôle reproductible de la vue**

```sh
ctest --test-dir build -R '^play_view$' --output-on-failure
DP_TEST_VULKAN=1 VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation xvfb-run -a build/tests/test_play_view
```

Le test couvre la conservation de la fenêtre, une texture, le dessin du texte, F5, F9, M, Page suivante, Échap et le retour à la grille. Il ne valide pas à lui seul la fidélité de la machine ou de l’état chargé.

**Résultats** — Compilation réussie. Les dix tests CTest ciblés passent en 87,01 s après reconstruction. Le contrôle Vulkan passe sans message de validation. Sur la fixture générée fix_gb_ref.gb, un essai complémentaire sous Xvfb avec SDL_VIDEODRIVER=x11 a vérifié le clic sur le bouton Play, la création de quick.state avec F5, l’envoi de F9 et le retour à la grille par Échap. Trace locale ignorée dans output/play-check-PO1NMy/. La reprise par clic sur une tuile de worker et la restitution exacte après F9 restent à vérifier de bout en bout. La suite intégrale reste à exécuter.

**Reprise** — Session 01 uniquement. Relever les latences avant de déplacer la supervision. Ne pas engager la session 02 dans la même passe.

### 2026-12-28 — Sessions 01 (P0a) et 02 (P0b)

**Base** — `ee588229`, puis `8ede6f2e` et `20f79134`. `8ede6f2e` n’avait enregistré que les deux fichiers nouveaux du travail
de la fenêtre commune ; `20f79134` ajoute les fichiers suivis. Les affirmations du plan ont été revérifiées dans le code.

**Livré**

- Trace : `DEEPEEL_CAMPAIGN_TRACE=FICHIER` (`src/explore/camp_trace.c`), une ligne JSON par événement en temps monotone :
  durées des étapes du superviseur, attentes de verrous, fusions, carte, transferts de textures, présentation, attente des
  entrées, vie de chaque tâche (identité, parent, technique, graine, état, région, score, motif du choix, coût de lancement,
  CPU, RSS, E/S, gain par classe, gain brut et doublons, motif de fin, remise en file), refus de lancement, seuils, bilan.
- Scénario : `DEEPEEL_CAMPAIGN_SCRIPT=FICHIER` envoie redimensionnements, clics, touches et fermeture par la file
  d’événements de la fenêtre commune (`src/explore/camp_script.c`, injection dans `livewin.c`).
- Banc : `tools/campaign_bench.py loop|witness|report`, deux CPU, plafond mémoire de 1500 Mio, serveur X privé pour Vulkan.
- Identité persistante des tâches et de leur parent dans `stack.tsv`. Avec `--unbounded`, une tâche refusée par la pile
  pleine est écrite dans `stack.tsv.overflow` et relue quand une place se libère, y compris après reprise.
- Bilan en fin de campagne : tâches lancées, terminées, arrêtées, échouées, tuées, en attente, sur disque, refusées ;
  octets observés répartis entre reprise, workers, joueur, binaires générés et inférence, avec le reste non attribué.
  Le fichier `<nom>.state` porte `refused` et `on_disk`.

**Pertes trouvées et corrigées**

- Les fichiers de couverture d’un enfant étaient supprimés dès que `coverage.bin` existait, même si la sauvegarde venait
  d’échouer. La suppression attend maintenant la réussite ; la pile n’est sauvegardée qu’après la couverture ; un échec est
  affiché, rend le code de retour 1 et la campagne n’est pas marquée complète.
- Une remise en file, une suite de run ou un instantané refusés par une pile pleine étaient perdus sous `--unbounded`.
- Le dernier delta d’un worker tué à l’arrêt était fusionné sans être crédité ; un worker tué pour la mémoire ne fusionnait
  pas sa couverture d’état ; un lancement impossible faisait disparaître la tâche (elle reste en attente).

**Vérification**

```sh
ctest --test-dir build -j1 -R '^(stack_targets|campaign_accounting|campaign_fixtures|live_buffer|map_png|maprender_cv|mapwin_cli|mapwin_kernel|watch_kernel|watch_kernel_gb|play_view)$'
```

Onze tests sur onze. `stack_targets` passe aussi sous AddressSanitizer et UBSan. `campaign_accounting` impose une pile de
cinq éléments, des fusions toutes tardives, un enfant tué, un arrêt par SIGINT, une reprise, puis une couverture impossible
à écrire : 10 tâches, 5 terminées et 5 en attente, aucune disparue, 5 reportées et 5 relues, 191 octets après le premier run
et 191 repris au second, 0 octet non attribué. Les comptes des six passages avec fenêtre sont réconciliés eux aussi.
`DP_TEST_VULKAN=1 VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation xvfb-run -a -s "-screen 0 1920x1080x24" build/tests/test_play_view`
passe sans message de validation ; avec l’écran par défaut de `xvfb-run` (640×480), le test échoue sur la taille de fenêtre.

**Latences (machine chargée : ces distributions ne sont pas représentatives)** — 16 CPU, campagne liée à 2, charge de 8 à
14, trois passages de 90 s sur `fix_bankwalk.gb`, sans film. Vulkan logiciel sous Xvfb, aucun GPU. Millisecondes.

| Opération | Logiciel p50 / p95 / p99 / max | Vulkan p50 / p95 / p99 / max |
|---|---|---|
| Intervalle entre images, grille | 34,6 / 37,3 / 42,2 / 218 | 51,7 / 65,8 / 80,2 / 161 |
| Intervalle entre images, Play | 17,1 / 19,3 / 24,2 / 209 | 22,9 / 28,7 / 32,7 / 1792 |
| Dessin de la grille | 1,47 / 2,67 / 6,48 / 312 | 18,5 / 32,4 / 47,1 / 672 |
| Présentation | 0,82 / 1,40 / 2,62 / 7,9 | 0,23 / 1,39 / 3,18 / 1268 |
| Pas de supervision | 0,48 / 10,2 / 23,7 / 31 | 0,70 / 7,1 / 13,9 / 16 |
| F5 → fichier d’état écrit (3 mesures) | p50 17, max 18 | p50 24, max 50 |
| F9 → image de l’état chargé (3, puis 2) | p50 68, max 68 | p50 85, max 85 |
| Clic sur une tuile → image (3, puis 2) | p50 52, max 54 | p50 84, max 84 |
| Bouton Play → image (3) | p50 71, max 74 | p50 99, max 100 |

Pic de mémoire résidente totale : 184 Mio en logiciel, 361 Mio en Vulkan. Pauses de plus de 100 ms : 5 en logiciel, 13 en
Vulkan ; la plus longue opération tracée à l’intérieur est le dessin lui-même quand il y en a une, deux pauses en logiciel
n’en contiennent aucune. Opérations les plus coûteuses au total : présentation et dessin, puis supervision (logiciel) ou
dessin, transfert et présentation (Vulkan). Aucun correctif choisi : le relevé doit être refait sur machine libre.

Limites du banc : la lecture d’une commande par l’enfant n’est pas horodatée, seul son effet est observé (le noyau n’a pas
été modifié) ; les workers de la fixture n’enregistrent aucun instantané, le banc copie donc la sauvegarde rapide du joueur
à côté d’eux pour que le clic sur une tuile ait un état ; sur un passage Vulkan la tuile ne s’est ouverte qu’après
plusieurs essais et le chargement n’a pas été mesuré.

**Témoin de couverture** — `campaign_bench.py witness`, 60 s par campagne, deux CPU, sans film ni fenêtre, charge de 5 à 6.
Les octets comptent le prouvé statique de l’inférence finale. Référence pour P4 et P5.

| Fixture | Octets observés | Octets par seconde CPU (3 passages) | Couverture finale atteinte à | Pic RSS |
|---|---|---|---|---|
| `fix_bankwalk.gb` | 4282 | 61,2 · 61,3 · 63,7 | 6 s (inférence) | 118 Mio |
| `fix_bankdata.gb` | 200 | 2,9 · 2,8 · 3,0 | 6 s | 121 Mio |
| `fix_gb_lock.gb` (nouvelle, 14 banques) | 4850 | 66,8 · 66,4 · 65,7 | 61 s | 170 Mio |

Ces fixtures saturent : la fourche les résout en quelques secondes. Elles détectent une perte de couverture, pas une
amélioration d’ordonnancement. P4 et P5 ont besoin d’une fixture que seuls les runs aléatoires font progresser.

**Non fait, non vérifié**

- Mort brutale du superviseur puis reprise : couverte par le test unitaire de la pile, pas de bout en bout.
- Disque réellement plein : simulé par un fichier impossible à écrire.
- Sans `--unbounded`, les refus restent des pertes, désormais totalisées ; l’écriture des bilans des scouts reste séparée.
- Suite complète, Windows, affichage réel et GPU physique : non lancés.
- Une ancienne version 0.621.0 relisant ce `stack.tsv` ignorerait les tâches à 15 champs.
- La deuxième case de P0 reste ouverte pour les deux premiers points.

**Prochaine expérience** — P6bis, un profil : activer le natif temporaire Mega Drive sur la fixture générée, rejouer la même
suite d’entrées en instrumenté et en natif, comparer les empreintes avec `deepeel desync`, et n’admettre son apport qu’à
empreintes égales. Avant toute retouche de la fenêtre (P1), refaire `campaign_bench.py loop` sur machine libre.

### 2026-12-31 — P6bis : SG-1000 et MSX

`.scout = DP_SCOUT_EARLY` pour SG-1000 et MSX (hôte commun `sg_main.cpp`). Essai par cartouche (Bank Panic, Gradius 2),
instantanés d'un film synthétique, couverture amputée d'une entrée sur trois : `scout-build` puis `scout-run` rendent
une couverture v1 (SG-1000 : 315 têtes retirées sur 566 retrouvées en quelques secondes). Comme sur Master System et
Game Gear, cet hôte ne rend pas d'état machine au scout : apport de couverture seulement. Comparaison d'empreintes
natif contre instrumenté : non faite (pas d'oracle `--interp` avec état chargé sur cet hôte). Restent sans natif
temporaire : PC Engine, SNES, Vectrex, DOS, GP32 (hôtes sans protocole d'entraînement).

### 2026-12-31 — P6bis : PC Engine, pas d'instantanés tels quels

L'état d'exploration PCE (`PceBridgeState`, `src/mach/pcemach.c`) suit la boucle de trame de `deepeel`, ligne
par ligne (`line`, `line_left`, `line_budget`, horloges VCE) ; `pce_state_io` du runtime natif suit la sienne
(`master_carry`, `cpu_target`). Un natif chargé d'un instantané d'exploration demanderait une conversion à
mi-trame : non fait, et ce n'est pas une impossibilité. Reste possible sans conversion : le natif qui rejoue un
film depuis le début (apport de couverture seul).

### 2027-01-01 — P6bis : Vectrex

Natif temporaire activé (`vectrex_host.c` suit `m0_train.h`, instantanés = état machine seul). Justesse : empreintes
natif = interpréteur sur 3 000 trames. En route : la campagne avec BIOS comptait 0 % (tailles d'index différentes),
corrigé. Restent sans natif temporaire : PC Engine, SNES, DOS, GP32.

### 2027-01-01 — P6bis : ce qui bloque PC Engine

Les instantanés de deepeel sont ceux du pont `pcemach.c` (`PceBridgeState`, boucle de trame par ligne), pas le flux
`pce_state_io` que l’hôte généré charge. Préalable au natif temporaire : faire tourner le pont sur la boucle de trame de
`pce.c`, ou écrire la conversion dans l’hôte. Sans instantanés, un scout parti de l’allumage n’apporte presque rien.

### 2027-01-01 — P6bis : SNES (0.629.0)

Natif temporaire activé (`.scout = DP_SCOUT_EARLY`). `snes_pc.c` suit `m0_train.h` ; les instantanés de deepeel sont
l'état machine de `snes_state_io` suivi de la manette du film, que le protocole conserve en queue. L'hôte reçoit aussi
`--load-state` et `--interp`. Test `tests/snes_scout.py` (ctest `snes_scout`) sur cartouche synthétique : gestionnaire NMI
retiré de la couverture, 7 instructions rapportées par le scout, plus aucune après reconstruction, état rendu relu par
deepeel, empreintes d'image et de course natif = interpréteur sur 30 trames depuis un instantané. Écarts : pas
d'essai sur cartouche réelle ni avec coprocesseur ; gain sur une campagne non mesuré. Restent sans natif temporaire :
PC Engine, DOS, GP32.

### 2027-01-01 — P6bis : PC Engine (0.630.0)

Le préalable est levé par conversion dans le runtime : `PceBridgeState` est déplacé dans
`m0boy/targets/pce/runtime/pce_bridge_state.h`, partagé avec `pcemach.c`, et `pce_bridge_state_io` le lit et l’écrit
depuis la boucle de trame de `pce.c`. La reprise se fait à la frontière de ligne ; le compteur de vblank du VCE, absent
du natif, est rendu tel quel : un état rendu par le scout n’est donc pas un chemin exact, seulement un point de départ.
`.scout = DP_SCOUT_EARLY`, HuCard seulement (rien pour le CD). L’image du scout est envoyée à la campagne (SNES aussi).
Test `tests/pce_scout.py` (ctest `pce_scout`) : gestionnaire d’interruption retiré de la couverture, 6 instructions
rapportées, plus aucune après reconstruction, état relu par deepeel, empreinte natif = `--interp` sur 30 trames.
Écarts : pas d’essai sur HuCard réelle ; gain en campagne non mesuré. Restent sans natif temporaire : DOS, GP32.

### 2027-01-01 — CPU du superviseur avec la fenêtre (pilote vidéo factice)

Environ 12 % d’un cœur sur une campagne NES. Au profil, l’essentiel est dans SDL (envoi de la texture et mise à
l’échelle en logiciel) et `memcpy`. Deux essais sans effet mesurable, annulés : dessin plafonné à 30 Hz ; image
identique non représentée (la toile change à chaque pas). À remesurer sur un pilote GPU avant tout travail Vulkan.

### 2026-12-31 — Audit des performances de l'exploration

Profil par plateforme (`--jobs 1`). Faits : NES, PCE, Mega Drive, NGP, GBA, Neo Geo (mesures dans
`docs/JOURNAL.fr.md`). Rien à gratter à court terme : WonderSwan (0,8 s pour 3 M pas) et Vectrex (0,2 s).
Leviers identifiés, non faits :

- **DOS** : chaque fourche copie et compare un état d'environ 5 Mo (RAM et provenance), l'essentiel du profil.
  Il faudrait `load_over`/`written_over` avec un suivi de toutes les écritures, services DOS compris ; aucune
  machine ne les implémente encore. Les temps mesurés varient de 0,2 à 1,3 s d'un run à l'autre : banc à
  stabiliser d'abord.
- **Game Boy** : la file est balayée linéairement dans `worker_main` (~7 %).
- **SMS** : `enqueue` (~21 %, défauts de cache de la table).

### 2026-12-31 — SMS : `enqueue`, essai sans gain

Un cache à correspondance directe (1 024 nœuds) devant la table de la fermeture statique a été essayé : rapport
identique, temps inchangé (8,8 s pour 8 M pas). Les nœuds offerts à chaque pas diffèrent presque toujours par les
registres ou la pile. Retiré. Piste restante : ne pas offrir de graine tant que (pc, vue) a son quota de contextes, ce
qui change les compteurs `duplicates` et `context_cuts`.

### 2026-12-31 — P5 : séquences de menu, essai rejeté

Option d'essai : 24 des 64 runs aléatoires n'envoyaient qu'un bouton à la fois (un choix toutes les 32 trames, puis
silence). Sur une ROM Game Boy, 10 M pas, deux tâches, une seule mesure : 18 004 octets naturels contre 22 623 sans
l'option ; 1 878 → 2 478 octets vus seulement sur chemin forcé. Moins bon : code non conservé. Une reprise partirait
d'un état réellement arrêté sur un menu, et non du lancement.

### 2027-01-01 — Play : vérification de l’état avant ouverture

Révision : 0.631.0, sur `9545e44d`. Chaque état écrit pendant une campagne est accompagné d’un fichier caché
`.id-<nom>` (version de deepeel, plateforme, SHA-1 du BIOS ou mode HLE, options de machine, manettes branchées,
profil d’émulateur). Play, le clic sur une tuile, F9 et la navigation refusent avec la raison un état écrit sur une
autre machine. Les instantanés du débordement disque sont listés quand `<tâche>/campaign` désigne cette campagne.
Les états sans description (anciennes campagnes, éclaireur natif) restent utilisables et sont signalés « non
vérifiés ».

Commandes : `ctest -R '^(play_state_id|play_pause|vectrex_bridge)$'` — 3/3. `play_state_id` couvre l’écriture de la
description, les refus (BIOS, profil, options, périphériques, description illisible), l’état ancien sans description, puis une
campagne avec débordement : états refusés non proposés (les siens, débordement compris), débordement non marqué
écarté.

Écarts : les manettes ne sont comparées que par la machine de Play (chargement), pas par la liste de navigation ;
les machines qui écrivent les instantanés de film en `.png` ne les voient toujours pas listés (défaut antérieur) ;
essais sur fixtures seulement, sans BIOS réel ni joueur.

### 2027-01-02 — P2 : dessin de la campagne sorti de `auto.c`

Révision : 0.632.0, sur `e26e989a`. `src/explore/camp_view.c` (530 lignes) contient le modèle de vue, les textes,
les rectangles des tuiles, le fil de rendu de la carte et le dessin de la grille et de Play ; `auto.c` passe de 3 822
à 3 338 lignes. La fenêtre reste tenue par `livewin.c` (seul propriétaire SDL) ; `auto.c` garde la boucle des
événements et des commandes. Aucun changement visible voulu.

Commandes (pilotes vidéo et audio factices, sans `DISPLAY`) : `ctest -R
'^(camp_view|play_view|play_state_id|play_pause|view_grid|covmap_rects|stack_targets|live_buffer|map_png|logpanel|campaign_accounting|campaign_timelines|scout_reuse)$'`
— 13/13. Nouveau test `camp_view` : grille, rectangles disjoints et dans la fenêtre, pixels des images des tâches,
clic sur la carte et sur le bouton Play, dessin de Play avec et sans image. Campagne de 45 s avec fenêtre et script
(`key PageDown`, `tile 0`, `key F5`, `key Escape`) sur `fix_bankwalk.gb` : Play ouvert, 604 images, un état écrit.

Écarts : pilote factice seulement, donc le rendu sur un vrai affichage n’a pas été regardé ; `vectrex_bridge` non
construit dans ce répertoire ; `campaign_fixtures` non relancé.

### 2027-01-02 — chronologies : films terminés ou interrompus, scout sec, nouvelles découvertes

`tests/campaign_timelines.py` (Game Boy, cartouches et films générés, sans écran, base TASVideos factice) observe
maintenant : un build natif refait sur du code nouveau (`DEEPEEL_SCOUT_REGROW="octets,secondes"`, contrôle de test) ;
un film terminé, inscrit `ok` dans `movies.txt`, puis le scout sec après 8 passes ; un film de 3 000 000 trames coupé
par `--time`, annoncé interrompu, puis rejoué à la reprise du même dossier. Les trois tests `campaign_accounting`,
`campaign_timelines` et `scout_reuse` passent (environ 7 min).

Deux défauts trouvés et corrigés dans `auto.c` : les passes natives coupées par l'arrêt de la campagne comptaient
comme sèches (d'où un « 8 passes sans code nouveau » faux) ; à la reprise, le build natif réutilisé, prêt avant tout
lancement, prenait les créneaux avant les films en attente, et le film interrompu n'était pas rejoué en instrumenté.
Les passes natives laissent désormais libres les créneaux que les films en attente peuvent occuper.

Non couvert : les mêmes chronologies sur une autre plateforme que la Game Boy.

### 2027-01-02 — P2 : joueur simulé, état productif et bilan refait

Test `campaign_player` (environ 150 s, sans écran) : une cartouche Game Boy n'ouvre un menu de 16 routines qu'après
240 trames avec les quatre boutons tenus, par des sauts calculés. Les entrées du joueur viennent d'un enregistrement
rejoué par la vraie session Play (`DEEPEEL_PLAY_REPLAY`).

- joueur inactif : aucune routine n'est une observation naturelle ; les fourches ne la rendent pas naturelle ;
- boutons pressés après l'arrêt des workers : 24 octets crédités au joueur, rapport et carte réécrits ;
- menu ouvert puis F5 pendant que les workers tournent : l'état entre dans la pile, et les runs qui en partent
  observent 9 routines que le joueur n'a pas choisies (valeurs d'un essai).

Play ne part que d'instantanés, écrits seulement sur des chemins naturels (ni fourche ni état fabriqué).
Défaut de test corrigé : les commandes de `DEEPEEL_CAMPAIGN_SCRIPT` n'étaient plus lues une fois la campagne
terminée avec Play ouvert.

Non essayé : un joueur humain avec une vraie manette sur un vrai affichage, et le gain sur un jeu commercial.

### 2027-01-02 — P2 : pression mémoire, swap, E/S et disque simulés

`tests/campaign_pressure.py` (ctest `campaign_pressure`, 23 s) lance deux fourches en même temps : la pile d'une
campagne interrompue est réécrite pour ne garder que deux fourches, sur une cartouche générée qui ne repasse jamais
par le même état. Commandes d'essai : `DEEPEEL_IO_PRESSURE_FILE` (pourcentage), `DEEPEEL_SWAP_FILE` et
`DEEPEEL_DISK_FREE_FILE` (Mio), `DEEPEEL_LOW_MEM_FILE` (Mio disponibles, vide : aucun), `DEEPEEL_FORK_ATTRACT` (les
fourches gardent la session d'attente ; sans elle, cette fixture les finit en 0,2 s). Vérifié :

- E/S à 80 % : une seule des deux fourches est suspendue ; à 25 % rien ne change ; à 5 % elle reprend et continue ;
- mémoire entre les deux seuils : rien n'est tué tant que le swap ne monte pas ; quand il monte, une fourche est tuée
  et remise en file, rien ne démarre, puis elle repart une seule fois au retour de la mémoire ;
- disque sous le plancher : la campagne s'arrête d'elle-même ;
- aucune tâche perdue, refusée ou non attribuée.

Défaut trouvé et corrigé : la limite de stagnation d'une exploration (`--stall-time`, 120 s pour une fourche) comptait
le temps où le processus était suspendu ; une fourche suspendue plus longtemps s'arrêtait dès sa reprise, avec sa file
non explorée. Test `core_limits_suspended` (échoue sans le correctif).

Comparaison des trois façons de libérer un créneau (fixture seulement, petites fourches) :

| Façon | Mémoire rendue | Délai | Coût de redémarrage |
|---|---|---|---|
| `SIGSTOP` | aucune (32 Mio gardés) | immédiat | nul |
| `SIGINT` puis reprise | 33 Mio | 114 ms | tout le travail : seuls `coverage.bin` et `identity.bin` sont écrits, pas la file |
| `SIGKILL` | 32 Mio | 7 ms | tout le travail (6 s CPU dans l'essai) ; la couverture déjà publiée reste |

La politique en place est donc gardée : suspendre pour les E/S (la mémoire n'est pas en cause), tuer et remettre en
file quand la mémoire manque (l'arrêt propre ne sauverait pas la file). La victime est choisie parmi les tâches sans
gain récent d'abord. Pas d'alternance : l'éviction se fait sous la moitié de la réserve, l'admission demande plus que
la réserve entière et le pic attendu de la tâche. Non mesuré : la mémoire et le coût sur une fourche d'un jeu
commercial, et une pression réelle sur la machine.
