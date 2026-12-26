# Recompilation « machine fidèle » : le modèle Saturn

Modèle actuel du port Saturn (m0boy, `targets/saturn/runtime/saturn_port_core.h`, émetteur
`recompiler/src/saturn_port.h`). La machine reste entière ; seul le processeur est remplacé par du code natif.
Il sert de modèle pour les autres plateformes. Le second modèle est décrit dans
[RECOMPILATION-PORTAGE.fr.md](RECOMPILATION-PORTAGE.fr.md).

## Principe

- **Code** : le code du jeu connu (statique et couverture) est traduit en régions C. Les registres invités restent dans la
  structure du processeur. Une région n'est activée que si les mots d'instructions en mémoire sont ceux qui ont été
  traduits.
- **Inconnu** : un code non traduit, modifié ou d'une forme non prise passe par l'interpréteur ; la campagne le relève et le
  réinjecte à la traduction suivante.
- **Temps** : chaque région consomme un budget de cycles, vérifié aux têtes de boucle. Le budget va jusqu'au prochain
  évènement : fin de ligne au plus, timer, lecteur CD, contrôleur système.
- **Périphériques** : un accès hors de la mémoire ordinaire remet d'abord les périphériques à l'heure, puis lit ou écrit la
  machine émulée.
- **Deux processeurs** : ils alternent tous les 256 cycles quand tous deux travaillent.
- **Interruptions** : prises entre deux régions.
- **Attentes** : les boucles d'attente reconnues (un bloc, sans écriture) sautent à l'évènement suivant.
- **GPU** : le VDP1 et la composition du VDP2 sont exécutés par des shaders.

## Ce qu'il garantit, ce qu'il coûte

Le jeu observe la même machine qu'avec l'interpréteur, aux approximations de temps près. Le coût est surtout autour du code
traduit : périphériques, accès mémoire, aiguillage
([audit Saturn](platform/saturn/AUDIT-RECOMPILATION.fr.md), [autres recompilateurs](AUDIT-RECOMPILATEURS.fr.md)).

## Pour l'appliquer à une autre plateforme

1. Traduction par régions avec garde sur les mots de code, interpréteur en secours et relevé des manques.
2. Budget de temps jusqu'à l'évènement suivant, au lieu d'un tick par instruction.
3. Accès mémoire ordinaire en ligne, périphériques par un appel à part.
4. Boucles d'attente sautées à l'évènement.
5. Mode fidèle conservé derrière une option de compilation, comme oracle.
