# Restes communs

Points ouverts repris des anciens plans (noyau, desync, nettoyage). Les restes propres à une plateforme sont dans
`platform/<plateforme>/`. La priorité courante est l'égalisation des plateformes :
[CONVENTIONS-PLATEFORMES.fr.md](CONVENTIONS-PLATEFORMES.fr.md). « à vérifier » : l'état n'a pas été contrôlé dans le code
lors de la réécriture du 27 décembre 2026.

## Noyau et couverture

- Retrait de `src/platform/sega/closure.c` (toujours présent) : conditionné à une vérité terrain SMS/GG établie par le
  propriétaire, puis à une comparaison octet à octet (`tests/truth_check.py`).
- Report `sat_site` par paliers dans la frontière du noyau (à vérifier ; la saturation est comptée).
- Résolution sur lectures matérielles (`arm_read`) hors NES (à vérifier).
- État du Z80 sonore dans les instantanés Mega Drive (à vérifier).
- Coupes « nonsense » (padding, echo, pile hors WRAM) absentes du noyau : le naturel peut inclure du padding (à vérifier).
- Domaines d'index : contraintes de contrôle, producteurs de RAM, décompresseurs longs, séquences de boutons.
- Campagne : mesurer à budget égal le gain du ciblage des trous et des sondes d'index
  ([CAMPAGNE.fr.md](CAMPAGNE.fr.md)).

## desync

- Reprise orchestrée depuis les états appariés, repères matériels plus fins qu'au bord de trame (à vérifier).
- Pilote Snes9x 1.43 v9 (à vérifier) ; flux d'écran EmuHawk SNES sous Wine ; flux d'écran côté source pour PCE.

## Structure et nettoyage

- Valeurs par défaut communes pour les enveloppes `DpMachine` (`clone`, `state_hash`, `poke`…).
- `render` et `watch` sur toutes les plateformes, à partir de l'image native (Saturn à vérifier).
- Commandes par plateforme pilotées par table (`platforms.c`) : seules les options communes sont factorisées.
- `run_path` (`src/explore/core.c`) : boucle unique trop longue, à découper avec un contexte de chemin.
- m0boy : squelette commun des émetteurs (tests de référence SG-1000 en place), audit des couches hôte des frontends.
