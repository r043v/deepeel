# Recompilation « vrai portage »

Objectif (demande du 26 décembre 2026) : un programme natif comme si l'auteur avait porté ses sources. Synchronisation à la
trame ou à la ligne, selon le matériel d'origine (timer, IRQ, évènement) ; DMA et autres périphériques gérés nativement.
Ordre : **Saturn, puis GBA et GP32**. État (27 décembre 2026) : **commencé sur la Saturn**, derrière `SATURN_NATIVE_SYNC` (voir plus bas) ; le modèle actuel est
[RECOMPILATION-MODELE-SATURN.fr.md](RECOMPILATION-MODELE-SATURN.fr.md), qui reste disponible comme mode fidèle et oracle.

## Différences avec le modèle fidèle

| | Fidèle | Portage |
|---|---|---|
| Unité de traduction | région de blocs | une fonction C par fonction du jeu |
| Registres invités | en mémoire | variables locales, mémoire aux frontières seulement |
| Appels | retour à l'aiguilleur | appels C directs |
| Temps | cycles comptés dans le code | aucun comptage ; le temps avance aux attentes |
| Périphériques | machine émulée, remise à l'heure à l'accès | appel natif direct quand l'adresse est connue |
| DMA | déroulé dans le temps | copie immédiate, fin signalée à la trame ou à la ligne |
| Interruptions | entre deux régions | aux attentes et aux retours de boucle |
| Vidéo | VDP émulés par shaders | idem, présentée à la trame |

## Synchronisation

Le temps de la machine n'avance qu'à ces points :
- attente du VBlank, et du HBlank si le jeu s'en sert (effets par ligne) ;
- attente d'un timer, d'une fin de DMA ou de dessin, d'une réponse du lecteur CD ou du son ;
- attente d'un drapeau écrit par l'autre processeur (deux fils d'exécution possibles, synchronisés à ces drapeaux) ;
- lecture d'un registre dont la valeur dépend du temps.

La granularité est la trame par défaut, la ligne quand le jeu programme des interruptions par ligne ou change des registres
vidéo en cours d'image.

## Étapes

1. **Reconnaître les attentes** : toute boucle qui attend le matériel devient un appel d'attente explicite, et un relevé
   dit celles qui restent.
2. **Retirer le comptage de cycles** du code traduit (option), le temps avançant aux attentes et aux accès.
3. **Résoudre les registres** à adresse connue en appels natifs, DMA compris.
4. **Traduire par fonctions**, registres en locales, appels directs ; aiguilleur pour les seuls sauts indirects non résolus.
5. **Processeur secondaire** sur son fil, synchronisé aux drapeaux.

Chaque étape se compare au mode fidèle : images aux mêmes trames de jeu, sauvegardes, son.

## Règle : le portage vise la vitesse, pas le cycle

Décision du propriétaire (28 décembre 2026), pour toutes les plateformes : le portage n'est pas strict, il court-circuite
au maximum (attentes, sondages, copies, registres). L'exactitude reste au mode fidèle et au mode trame ou ligne.

- Le son et ses évènements sont cadencés par les timers et interruptions du jeu, livrés à la ligne ou à la trame, comme
  le ferait le portage de l'auteur. Compter des cycles n'est admis que si aucun raccourci ne donne un son juste à
  l'oreille.
- La preuve du portage ne demande pas un son identique à l'octet. Elle compare ce qui s'entend (`deepeel desync
  audible` : suite des écritures sonores par trame, niveau et spectre) avec une tolérance écrite dans le test. La preuve
  exacte reste celle du mode fidèle.

## Limites

- Le code chargé ou modifié en RAM garde ses gardes.
- Les sauts indirects non résolus gardent un aiguilleur.
- Le code jamais exécuté ni trouvé statiquement reste à découvrir par la couverture.
- La précision au cycle est abandonnée : un jeu qui compte le temps en boucles d'instructions demande un cas particulier.
- Exception GP32 : les gestionnaires IRQ et FIQ gardent le comptage (pas fidèle), car leur durée décide de la fusion
  des requêtes des timers. Le temps du programme principal reste nul : une image qui demande plus d'une trame sur la
  machine arrive une trame plus tôt dans le port.

## Avancement sur la Saturn (27 décembre 2026)

| Étape | État |
|---|---|
| 1. reconnaître les attentes | faite : le traducteur les liste dans `port/port_waits.txt` ; 254 boucles non reconnues sur Burning Rangers |
| 2. ne plus compter les cycles | faite : le temps avance aux attentes et aux accès périphériques (64 cycles par accès), soupape sur les boucles non reconnues |
| 3. registres à adresse connue, DMA | DMA seulement : les transferts SCU ne prennent plus de temps machine |
| 4. une fonction C par fonction du jeu | à faire |
| 5. second SH-2 sur son fil | à faire |

Observation de l'outil (Burning Rangers, 4000 trames sans envoi d'images) : 18,8 milliards d'instructions hôte contre
24,2 en mode fidèle, sur un déroulement différent. Le jeu atteint le titre, puis revient au logo, alors que le mode
fidèle atteint « Data Select » : cause non vérifiée. Le coût de 64 cycles par accès est un réglage empirique sur ce
seul jeu (à 16, la cinématique ne s'affichait pas). Sauvegardes et son non comparés.
