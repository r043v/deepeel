# Recompilation « vrai portage »

Objectif (demande du 26 décembre 2026) : un programme natif comme si l'auteur avait porté ses sources. Synchronisation à la
trame ou à la ligne, selon le matériel d'origine (timer, IRQ, évènement) ; DMA et autres périphériques gérés nativement.
Ordre : **Saturn, puis GBA et GP32**. État : **pas commencé** ; le modèle actuel est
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

## Limites

- Le code chargé ou modifié en RAM garde ses gardes.
- Les sauts indirects non résolus gardent un aiguilleur.
- Le code jamais exécuté ni trouvé statiquement reste à découvrir par la couverture.
- La précision au cycle est abandonnée : un jeu qui compte le temps en boucles d'instructions demande un cas particulier.
