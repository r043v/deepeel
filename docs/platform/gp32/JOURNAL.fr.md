# GP32 : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## GP32 — exécution ARMv4T (23 décembre 2026)

L’exploration GP32 exécute désormais les instructions ARM et Thumb avec
le nouveau cœur partagé de m0boy. La MMU et les caches restent propres à la GP32.

## GP32 — analyse ARM 32 bits (23 décembre 2026)

Les branches et les appels indirects utilisent le décodeur ARMv4T commun.
Une paire MOV LR, PC suivie d’un transfert ne forme un appel que si les
deux conditions concordent. Les encodages ARMv5 de BLX sont écartés.
La propagation des constantes suit aussi les décalages par registre et les
opérations logiques et multiplications Thumb à opérandes connus.

## GP32 — analyse Thumb ARMv4T (23 décembre 2026)

L’analyse de flux utilise le décodeur commun de m0boy. Elle écarte désormais
les 112 variantes de BX dont les trois bits bas ne sont pas tous nuls.

## Les longues sessions se voient avancer (0.614.3, 24 décembre 2026)

- Les pas des sessions « attract » et des films ont leur propre budget. La ligne de progression ne les comptait pas :
  pendant les dernières minutes, elle répétait le même nombre et la commande semblait figée (GP32, Her Knights). Elle
  affiche maintenant `session steps` à part, et la vitesse compte les deux.
