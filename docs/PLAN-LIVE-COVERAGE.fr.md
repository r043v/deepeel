# Priorité des snapshots dans Live Coverage

## Bilan avant modification

- `auto.c` supervise des processus mono-worker. Il résout les films depuis TASVideos,
  applique le profil du replay, puis combine les fichiers de couverture des enfants.
  Les versions voisines ont leur propre union et alimentent la carte par transposition.
  Le contrôleur d'entrée de film explicite contient une dérogation historique avec une
  version BizHawk forcée. Elle enfreint le contrat de métadonnées du dépôt.
- `core.c` écrit un état atomique toutes les 300 trames sur le replay sans décalage.
  Le superviseur répartit ensuite le gain global observé entre tous les fichiers qu'il
  voit au même passage. Le score dépend donc du moment du sondage, de la vitesse
  du replay et de l'activité des autres enfants. Les checkpoints internes du noyau,
  les états exportés et les images de résumé TAS sont trois mécanismes distincts.
- L'attract au démarrage et le prolongement sans entrée en fin de film observent la
  ROM. La création de snapshots profonds passe par la branche des entrées aléatoires
  ou des segments de film. En mode observation, les checkpoints internes du film
  sont inutiles à la campagne. Les états des films sont ramassés pendant et après
  le replay. Les états profonds étaient ramassés essentiellement à la fin de l'enfant.
- `stack.c` estime les nouveaux octets par seconde CPU selon la technique, le score
  et le rendement du voisinage temporel. Un lancement sur huit réserve une place à
  la technique la moins utilisée. Le rang par inversion de bits favorise une répartition
  grossière en cas d'égalité. Chaque tâche manette monopolise toutefois quatre runs
  consécutifs dans un enfant. Les voisins et les répétitions peuvent partir ensemble.
  La pile et les statistiques sont persistées dans un fichier versionné.
- Les runs manette attendent au moins une minute de jeu avant la coupe, puis coupent
  à dix secondes sans découverte. Les fourches ont un délai mural de trente minutes.
  Une série globale de fourches sans gain peut fermer l'accès aux snapshots restants.
  Le noyau a ses propres bornes, déduplications et mécanismes de reprise.
- Le plafond CPU repose sur le nombre de cœurs et un coût par plateforme. Les
  lancements intègrent déjà la RAM disponible et le RSS observé. La pression I/O
  suspend des fourches et la pression RAM peut tuer puis replanifier un enfant.
  Le superviseur publie la couverture, les images partagées et les phases dans la
  fenêtre SDL. Les tuiles vides reflètent le plafond matériel plutôt que le travail actif.
- L'inférence statique complète s'effectue à la fin. Un bloc homogène 00/FF peut
  être signalé tôt comme remplissage probable. Un accès concret doit toujours primer.
  Il serait risqué de désassembler linéairement les zones noires et de les compter
  comme couvertes. Le code bancarisé et les données de fin de jeu y resteraient ambigus.

## Plan

1. Mesurer les accès et découvertes au moment du replay, sur une fenêtre de cinq
   secondes de jeu par défaut. Publier le score avec l'état atomique et conserver la
   lecture des anciens noms. Calculer le bonus de proximité dans l'index ROM compact.
2. Distribuer les graines manette à raison d'un run par tâche, avec un premier
   passage dans les régions du film les moins servies. Préserver la diversité des
   techniques et appliquer une pénalité progressive aux revisites.
3. Donner aux runs stériles un essai court et aux runs productifs davantage de
   temps. Donner au moins un essai aux fourches des régions encore intactes.
4. Dimensionner les admissions selon l'activité CPU récente et la RAM disponible,
   conserver la protection I/O, afficher la capacité courante et les tuiles actives.
5. Repérer le remplissage probable au départ sur les images GB. Mesurer le balayage
   avec un film TAS résolu et une ROM locale rapide, puis exécuter la suite du noyau.

## Journal

- Bilan initial établi avant modification du code.

## Extension demandée pendant le chantier

- Conserver, pour chaque snapshot TAS, les blocs ROM effectivement visités pendant
  la même fenêtre. Indexer les états (y compris ceux sur disque de débordement)
  dans le dossier du rapport. Une requête par offset physique classera les états
  par distance minimale et donnera leur chemin pour une reprise manuelle.
- Exécuter périodiquement la même inférence que celle de clôture sur une copie de
  la couverture fusionnée. Publier les classes uniquement à la fin de chaque
  passe. La version finale reste nécessaire pour intégrer les derniers résultats.
  La cadence doit amortir le coût de la passe et éviter son chevauchement.

### Recherche par adresse

1. Produire un index auxiliaire par snapshot TAS et par snapshot profond, avec
   le chemin de l'état, son score et les intervalles récents d'accès sur des
   blocs physiques de 64 octets. Fusionner les blocs contigus à l'écriture.
   Publier l'index atomiquement après l'état. L'index appartient au dossier de
   campagne, même lorsque l'état est sur le disque de débordement.
2. Ajouter `deepeel ROM --snap-target OFFSET [--out DIR]`. Accepter aussi un
   intervalle inclusif et la notation GB banque:adresse. Trier d'abord par
   distance minimale entre le bloc accédé et la cible (0 en cas de
   recouvrement), puis par score décroissant, puis par chemin pour stabiliser
   les égalités. Afficher l'intervalle le plus proche et le chemin utilisable
   avec `explore --from-state`. Vérifier que l'état existe encore.
3. Les anciens états restent relançables. Une distance nécessite les accès
   observés pendant leur création. Une absence d'index ancien doit être
   signalée et ne doit pas être interprétée comme une distance infinie.
   Pour une région où il n'existe aucun accès direct, les voisins les plus
   proches restent des points d'entrée potentiels, avec une précision de 64 octets.

### Inférence pendant la campagne

1. Factoriser le lancement de la passe statique de clôture pour la partager avec
   une passe périodique. Utiliser un répertoire de travail distinct, un seul
   processus d'inférence en vol et la priorité basse existante.
2. Déclencher après un délai (60 secondes comme point de départ) et un changement
   de l'union. Prévoir la RAM du processus dans les admissions. Garder la boucle
   SDL et la récolte des enfants disponibles pendant le calcul. Une cadence
   systématique sur une couverture inchangée consommerait du CPU sans gain.
3. Rafraîchir les inférences et le code probable après publication complète.
   Les observations réalisées depuis le début de la passe priment à l'affichage.
   Conserver une passe finale sur le dernier état fusionné et garder les
   inférences séparées des octets observés et de la récompense de couverture.
   Vérifier un arrêt SIGINT pendant une passe et un redémarrage avec sorties
   existantes. Reporter le coût réel avant de retenir la cadence par défaut.

### Validation prévue

- Contrats du noyau via `ctest --test-dir build --output-on-failure`.
- Super Mario Land (World), film 6596M déjà présent dans le cache TASVideos,
  et un second film GB si nécessaire. Examiner l'ordre de dispatch par région,
  les scores à rayon nul et non nul, la reprise d'un état retourné par la
  recherche, l'absence de captures pendant l'attract, et la cadence d'inférence.
- Comparer à durée et budget CPU égaux le nombre d'octets observés, de régions
  lancées et de répétitions avant le premier passage complet. Les valeurs
  restent des observations de l'outil. Ne pas tirer de conclusion sur la
  synchronisation complète à partir d'une campagne courte.

## Journal de reprise

- Avant la demande d'arrêt, un premier lot était déjà présent dans l'arbre de
  travail. Il couvre le score côté replay, le dispatch par région, les essais
  manette unitaires, la stagnation, l'admission des workers et le marquage
  initial du remplissage GB. La compilation intermédiaire a abouti.
- La capture des intervalles d'accès côté noyau a été amorcée pour la recherche
  ciblée. Le branchement de l'index dans le superviseur, la commande de recherche,
  l'inférence périodique et la validation complète restent à faire. La dernière
  modification du noyau n'a pas été compilée. Aucune campagne GB de validation
  n'a été exécutée.
- Les modifications Neo Geo déjà présentes à l'ouverture du chantier
  appartiennent au travail en cours dans le dépôt. Préserver ces changements.
- À la reprise, vérifier aussi le cycle de vie lors des arrêts et reprises, la
  détection de saturation de la pile, le coût des scans de proximité et les
  écarts de temps de jeu selon la cadence d'une machine. Relier le changement
  visible à l'historique ou à une version de projet avant livraison.

## Implémentation et vérifications

- Le superviseur consomme le score publié avec l'état. Le score compte les
  premières observations du replay absentes de l'union au démarrage, sur une
  fenêtre glissante de 300 trames, environ cinq secondes sur GB. Les blocs
  proches d'un accès récent ajoutent jusqu'à 256 points si des octets restent
  à observer. Les blocs homogènes 00/FF sont exclus du bonus. Le pointage se
  fait à la granularité de 64 octets. Un balayage de données dont le noyau
  détecte tardivement la nature peut encore contribuer au score pour ses
  premiers accès.
- Un premier essai favorise une région inexplorée de 1 800 trames. La pile
  alterne techniques et régions, puis accorde un deuxième essai indépendant
  aux états manette. Les suivants exigent un gain d'au moins 64 octets.
  La stagnation manette se mesure sur le temps émulé. Un essai dure au moins
  900 trames, avec un seuil d'inactivité de 480 à 1 800 trames et une limite
  de 10 800 trames. La stagnation d'une fourche bornée tient désormais compte
  des lectures et copies en plus du code.
- En cas de saturation de la pile, l'ajout d'un snapshot TAS est remis au
  prochain sondage avec toutes ses techniques. Un état profond dont la
  planification échoue reste consultable par son index. Le chemin de l'état
  dans l'index est absolu. Les index d'autres versions de ROM sont exclus.
- La passe statique périodique utilise le même noyau que la passe finale et
  deux dossiers distincts. Elle attend une variation des preuves et des
  ressources disponibles. L'union n'importe les hypothèses que si les deux
  sections de classification sont complètes. La passe finale repart de
  l'union après la récolte des enfants. L'intervalle de 60 s limite le coût
  sous charge et peut être réglé avec `DEEPEEL_INFER_EVERY`.
- Premier essai de 65 s sur Super Mario Land (World), film 6596M (BizHawk
  2.9.1 selon TASVideos), limité à quatre CPU. Le replay a atteint les
  43 755 trames, les 145 états du film ont été indexés et le dossier attract
  n'a produit aucun état. Sur cette exécution intermédiaire, cinq passes
  périodiques et la passe finale ont publié leurs résultats. Le classement
  pour `02:6000` a remonté des états à distance zéro au sens des blocs de
  64 octets. Le journal de pile contenait 84 lancements.
- La campagne de validation de 65 s sur Super Mario Land a de nouveau rejoué
  les 43 755 trames. Elle a produit 183 états indexés, dont 145 issus du TAS.
  Les journaux d'exploration ont montré des essais depuis 25 régions du film.
  Après SIGINT, la campagne suivante a repris 546 tâches en attente sans
  rejouer les deux sessions terminées. Sur Super Mario Land 2, l'essai de
  30 s avec le film 3746M a produit 72 états indexés, dont huit issus du TAS.
  La fiche TASVideos donne 2 752 trames et le lecteur a décodé 2 418 trames
  dans le fichier local. Les mesures de ce second essai portent sur ce fichier.
- Sur les deux ROMs, la notation GB `02:6000` et la plage physique
  `0xa000-0xa000` ont donné le même classement. Le score départage les
  distances égales et chaque premier état a été rechargé par le noyau.
  L'attract est resté sans état publié. Les passes périodiques et finales
  ont abouti. Un contrôle de la pile a confirmé la priorité d'une région
  jamais lancée même face à un snapshot mieux noté d'une région active,
  ainsi que l'admission atomique des techniques.
- Une comparaison du premier replay à rayon 0 et 128 a montré une saturation
  uniforme de l'ancien plafond sur les 17 états en commun. Le bonus décroît
  maintenant avec la distance et se rapproche progressivement de son plafond
  au fur et à mesure que le nombre de voisins non observés augmente.
- Le bénéfice net par rapport à la version précédente reste à mesurer à
  budget CPU et durée égaux, sur plusieurs jeux et sur des campagnes longues.
  Les essais courts valident le dispatch et les résultats de la recherche
  par adresse. La couverture complète du jeu reste à mesurer.
- Avec le nouveau bonus, les runs de contrôle à rayon 0 et 128 ont produit
  28 états identiques octet pour octet aux mêmes trames de Super Mario Land.
  Le rayon 128 leur a donné entre 70 et 189 points supplémentaires.
- Comparaison isolée des deux ordonnanceurs avec les mêmes 145 snapshots et
  scores de Super Mario Land, quatre places et un débit de fin identique
  simulé. Sur les 24 premiers lancements, la pile historique a choisi
  quatre régions et dix états distincts. La nouvelle a choisi 24 régions
  et 24 états distincts. Ce contrôle mesure la répartition des admissions.
- La fenêtre SDL en mode virtuel a produit une capture contenant la couleur
  du remplissage probable et celle du compteur de workers. Le test de
  `--movie-file` a récupéré BizHawk 2.9.1 depuis TASVideos et a produit des
  snapshots indexés. Les offsets décimaux et les adresses GB ont donné un
  classement identique.
- Un test a suspendu le processus d'inférence périodique avant d'envoyer
  SIGINT au superviseur. Le superviseur a arrêté et récolté ce processus,
  fusionné la couverture des enfants et publié l'inférence finale.
- Lors d'une exécution parallèle de CTest, `core_movie_bursts` a épuisé
  son budget global avant le premier checkpoint. Il a réussi cinq fois
  isolément. La fixture utilise désormais un worker pour tester le
  déclenchement des checkpoints et de leurs essais manette de façon stable.
- Validation finale après configuration et compilation. CTest a exécuté
  les 224 entrées avec quatre tests en parallèle. Résultat de 223 réussites,
  aucun échec et un test ignoré (`lr_gambatte_parity`).
  Les essais GB, la reprise après SIGINT et la comparaison des ordonnanceurs
  sont terminés. La prochaine mesure est la couverture comparée de campagnes
  longues, à ressources identiques.

## Ciblage automatique des trous

Le superviseur utilise les mêmes intervalles d'accès que la recherche manuelle
`--snap-target`. Il recalcule les cibles après publication de l'inférence et
au plus toutes les dix secondes lorsqu'une place se libère. Un accès situé à
512 octets ou moins peut servir de point de départ. Le rayon se règle avec
`--snap-radius N`. Le classement tient compte
de la distance, du nombre et de la nature des octets à résoudre et du rendement
déjà mesuré pour la technique. Une exécution forcée seule reçoit moins de poids
qu'un octet inconnu ou qu'un indice indépendant de code.

| Part des octets encore à résoudre, hors remplissage homogène | Part des admissions ciblées, si un candidat est disponible |
| --- | --- |
| Plus de 50 % | Jusqu'à 1 sur 8 |
| Entre 20 % et 50 % | Jusqu'à 1 sur 4 |
| 20 % ou moins | Jusqu'à 1 sur 2 |

Les quotas s'appliquent pendant le balayage large. Les films et l'admission de
la technique la moins servie gardent leur priorité. Un seul worker cible à la
fois un secteur de 1 Kio. Après deux essais sans réduction du nombre d'octets
à résoudre, le secteur attend une nouvelle preuve. Le journal de pile conserve
ces tentatives lors d'une reprise. En fin de campagne, une graine manette
supplémentaire par snapshot éligible permet de poursuivre si la file ordinaire
est vide. La fenêtre indique l'adresse ROM visée par chaque worker ciblé.
`DEEPEEL_SNAP_TARGETS=0` désactive le ciblage automatique.

Sur Game Boy, le scan initial cherche les suites contiguës d'au moins
64 octets identiques valant `00` ou `FF`, y compris aux frontières des blocs
de la carte. Leur couleur indique du remplissage probable. Une observation
dynamique prime sur cette indication. L'inférence affine la carte en cours
de campagne et à la fin. Une plage uniforme peut contenir des données valides
ou des instructions et une plage inutilisée peut contenir des octets
hétérogènes. L'outil laisse les plages sans preuve suffisamment solide dans
les classes inconnues ou suspectes.

### Suivi du ciblage automatique

- Le premier essai visible sur Super Mario Land a montré que de longues
  exécutions forcées pouvaient faire passer des secteurs artificiels devant
  des trous sans accès. Leur poids a été réduit. Les plages homogènes
  détectées au démarrage restent disponibles comme indice de remplissage
  pour l'ordonnanceur, même après une exécution forcée.
- Vérification de l'ordonnanceur sur des cas déterministes. Le test couvre
  la priorité du balayage large, l'admission ciblée, l'exclusion d'un secteur
  déjà actif, le quota réservé à la technique la moins servie et la reprise
  des essais et du budget d'un secteur.
- Cas de fin de campagne construit à partir d'états et d'intervalles réels
  de Super Mario Land. La carte de départ ne laisse que 64 octets à résoudre
  à `0x9a80` et une plage de 594 octets `FF` classée comme remplissage.
  Deux graines de réserve ont ciblé le trou. Leur échec a fermé le budget
  du secteur avant le troisième essai et le compteur a été sauvegardé.
  Les trois index placent l'accès le plus proche à un octet du trou.
  Avec le dernier état, un rayon de zéro ne lance aucun essai et un rayon
  d'un octet le lance. La commande manuelle retourne la même distance.
- Comparaison indicative de 110 secondes sur Super Mario Land, avec deux
  CPU logiques réservés par campagne, même film et même exécutable. Le
  ciblage actif a atteint 23 546 octets observés et 26 821 connus en incluant
  le code prouvé statiquement. Le témoin a atteint 20 947 et 24 853 octets.
  La campagne ciblée a lancé neuf essais ciblés. Les huit terminés n'ont
  réduit aucun de leurs secteurs, et le neuvième a été interrompu avec la
  campagne. La différence globale dépend donc de l'ordre des admissions
  et des autres essais. La comparaison doit être reproduite avant de
  conclure à un gain systématique.
- Le scan brut de Super Mario Land marque cinq plages, soit 1 204 octets,
  dont 594 octets `FF` de `0x7dae` à `0x7fff`. Celui de Super Mario
  Land 2 marque 116 plages, soit 23 088 octets, dont 2 048 octets `00` de
  `0x77680` à `0x77e7f`. Les fenêtres SDL ont été ouvertes sur le bureau
  pour les deux jeux.
- La campagne finale visible sur Super Mario Land 2 a lancé huit essais
  ciblés en 70 secondes. Sept se sont terminés avant l'arrêt. Dans le
  secteur de `0xec80`, le nombre d'octets non résolus est passé de 567 à
  565 pendant un essai. Les six autres secteurs terminés sont restés
  stables. Aucun enfant n'a échoué et la dernière passe d'inférence a
  publié la carte après SIGINT.
- La reprise avec le dernier exécutable a conservé les deux échecs du
  secteur synthétique et la graine restante sans relancer le trou.
  La suite CTest finale donne 224 réussites, aucun échec et un test
  optionnel ignoré (`lr_gambatte_parity`).

### Film Game Boy DMG 2091M

- Le chargeur VBM existant est partagé avec le chargement commun des films,
  Live Coverage et la capture desync. Le 2091M déclare 43 725 trames et
  contient 43 726 entrées. TASVideos résout VBA-rr v24 avec le premier nombre.
- Live Coverage lancé avec le film 2091M et la ROM World v1.0.
- Le rejeu m0boy du 2091M est confirmé synchronisé jusqu’à la fin avec
  l’émulateur de référence VBA-rr v24. La comparaison automatisée
  nécessite un pilote VBA-rr pour produire le flux DSY2 de référence.
- Vérifié sur le film réel : rejeu Live Coverage jusqu'à 43 726 entrées,
  capture DSY côté m0boy jusqu'à la trame 43 725, puis poursuite de
  l'exploration depuis les snapshots. CTest : 224 réussites, contrôle
  optionnel de parité Gambatte ignoré.

### Retour du run DMG 2091M et recherche des derniers trous

Le run de Super Mario Land v1.0 finit en 11 min 32 s. Le fichier
`coverage.bin` contient 15 455 octets de code exécuté, 44 514 de données
observées et 596 de code prouvé statiquement. Ces 60 565 octets donnent
92,4 % de la ROM de 65 536 octets. Les 4 971 restants sont répartis en
2 030 octets exécutés sous forçage, 170 de code suspect, 1 522 de données
suspectes et 1 249 de remplissage présumé (tous à `FF`). Aucun octet
n'est totalement sans catégorie. Il reste 3 722 octets à vérifier si
l'on met le remplissage présumé de côté.

- Exposer le nombre de tâches éligibles et celui des réserves à cible.
  À la fin du run, les 373 entrées aléatoires affichées ne se
  traduisent par aucun départ. Réutiliser les créneaux libres pour des
  modes encore non essayés, en gardant les réserves conditionnelles pour
  les cibles étayées.
- Essayer un rejeu sans touches à partir de snapshots de jeu actif,
  répartis sur le film. Choisir en priorité les états proches d'une
  expiration observée, puis échantillonner le reste. Laisser au
  minuteur le temps d'expirer même si la couverture stagne entre-temps,
  puis observer la transition. Comparer à budget CPU égal aux replays
  aléatoires et dédupliquer les états équivalents. Garder ces essais
  distincts de l'attract et ne pas leur faire produire de snapshots.
- Pour chaque plage à vérifier, partir des accès aux deux bords dans la
  même banque. Garder le PC lecteur ou sauteur, le mapping ROM actif,
  le snapshot et, aux sites utiles, la base, l'index, le pas et l'origine
  des opérandes. Inverser les expressions simples avec les bornes
  observées, puis remonter vers les conditions qui produisent l'index
  ou choisissent la banque. Rejouer depuis le snapshot et garder une
  hypothèse comme telle jusqu'à l'accès constaté. Commencer notamment
  par la plage de données suspectes `0xdcc4–0xdd13` du fichier ROM.

Mise en œuvre. Un snapshot TAS sur seize alimente un essai sans touches sur
la ROM principale. Un seul essai à la fois, au moins 28 800 trames de jeu
pour laisser expirer un minuteur long, arrêt après 18 000 trames sans
découverte (environ cinq minutes émulées à 60 Hz), plafond de 46 800 trames. Le pad chargé est
explicitement relâché. Ces essais n'émettent aucun snapshot. La fenêtre et
le journal distinguent ces essais, les travaux ordinaires en attente et les
réserves conditionnelles.

La recherche automatique privilégie les accès qui encadrent la cible dans
la même banque GB et ajoute un bonus lorsque le même site a lu aux deux
bords. Les nouveaux index conservent un témoin de lecture CPU par bloc de
64 octets dans la fenêtre récente. `--snap-target` affiche les témoins
proches des deux bords (offset lu, offset de l'instruction et adresse bus).
Les anciens index restent utilisables. Il reste à remonter des témoins à
l'expression qui produit l'adresse, à résoudre les conditions sur ses
opérandes et à en mesurer le rendement. La sélection des essais sans pad
reste temporelle, sans détection automatique du compteur du jeu.

Confiance du code. La classe « forcé » est un bit, sans profondeur.
Elle réunit les inversions sans témoin et les états fabriqués, dont les
solutions locales de branchement validées par rejeu. Le solveur modifie un
octet de RAM avant le test et vérifie que le test prend naturellement
l'autre issue. Cela prouve une transition locale pour cet octet, mais pas
que le jeu peut produire cette valeur. Le profil de recompilation GB
exporte le code forcé en `0x5` (exécuté et spéculatif). Le générateur Meta
peut le compiler selon le décodage, les preuves de données et le budget.

Vérification DMG. Rejeu 2091M jusqu'à la trame 43 726, avec 36 snapshots
indexés. Pour la cible `0xdcc4–0xdd13`, le snapshot de la trame 25 200
a un témoin à `0xdcc1` et celui de la trame 26 400 en a un à `0xddbf`.
Les deux lectures viennent de l'instruction `LD A,(HL+)` à l'offset
`0x21df` (adresses bus `$5cc1` et `$5dbf`, banque 3). La distance
grossière du premier snapshot vaut zéro car son bloc chevauche la cible.
Le témoin à trois octets du trou permet de situer l'accès exact. Pour
tester l'hypothèse d'un parcours de table, remonter la valeur chargée
dans HL et les conditions d'arrêt de la boucle, avant de chercher un
index. Un rejeu sans touches depuis le snapshot de la trame 1 200 s'est
arrêté sur stagnation après 28 800 trames avec les réglages initiaux,
avec 4 856 octets de code
observés. L'apparition du message « Time Over » n'a pas été vérifiée.

Le désassemblage de `$21C0–$21DF` donne une piste concrète. Sur la branche
dont la base est `$4000`, le code lit une table de pointeurs indexée par
`[$FFE4]`, puis une seconde table indexée par `[$FFE5]`. En banque 3,
les valeurs `[$FFE4] = 0` et `[$FFE5] = 2` donnent statiquement
`$503F` puis `$5CC2`, soit l'offset ROM `0xdcc2`, deux octets avant
la cible. Cela reste une hypothèse à vérifier sur un état qui conserve le
mapping de banque et prend cette branche. Le parseur peut s'arrêter
avant d'atteindre la cible.

### Bilan du run 2091M avec rejeux sans touches espacés

Le run du commit `243123af` termine à 60 643 octets connus hors suspects
sur 65 536 (92,5 %), soit 78 octets de plus que le run précédent. Le score
arrondi de 92,5 % apparaît à 3 min 30 s. À 7 min 57 s, il reste trois
workers de forks, une tâche de fork en file et 266 réserves aléatoires
conditionnelles. Le TAS a rejoué ses 43 726 entrées sans stagnation.

Les neuf essais sans touches consignés dans `snapshots.tsv` ont consommé
153,7 secondes CPU et apporté 32 octets inédits au moment de leur passage.
Le snapshot de la trame 9 600 en apporte 22 et celui de la trame 33 600 en
apporte 10. Les sept autres n'en apportent aucun. Ces gains ne permettent
pas d'attribuer l'écart de 78 octets aux seuls essais sans touches, les
autres techniques ayant également tourné. L'apparition de « Time Over »
reste à vérifier.
