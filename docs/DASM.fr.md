# deepeel dasm : listing complet de la ROM

`deepeel dasm ROM --cov JEU.cov -o jeu.asm [--notes notes.txt] [--review a_relire.txt]`

Le `.cov` est celui d'une exploration (`deepeel explore ROM --cov JEU.cov`, ou la campagne automatique).
Sans `--cov`, la commande cherche `<ROM sans extension>.cov`. La console se déduit de l'extension ou de `--console`
(gb, gbc, nes, pce, sms, gg, sg, md, ws).

Le listing est dans l'ISA d'origine de la console, pas dans le C de la cible. Rien n'est assemblé ni exécuté.
Chaque octet apparaît une fois : instruction (code prouvé), `db` (données lues par le jeu, ou octets que rien n'a
atteints), `ds` (remplissage de 32 octets identiques ou plus).

## Commentaires pour la relecture humaine

- Automatiques : nombre de passages et provenance de chaque instruction, nom du registre matériel touché (lu ou écrit),
  références croisées sur chaque étiquette, et `[à relire]` pour le code suspect, atteint par le flot statique
  seulement, ou dont la longueur diverge entre le désassembleur et le flot.
- `--review FILE` écrit ces lieux à relire dans la syntaxe des notes.
- `--notes FILE` : une ligne par note, `BB:AAAA ; texte` (commentaire `;; ` au-dessus de la ligne) ou
  `BB:AAAA = nom` (renomme l'étiquette). Les notes sont fusionnées par adresse : elles survivent à une régénération.

## Limites

- Les nombres de passages sont des observations de l'outil (machine concrète, RAM à zéro), pas des mesures de matériel.
- « Non atteint » veut dire que l'exploration ne l'a pas vu, pas que c'est inutile.
- Les étiquettes ne sont posées que pour les cibles résolues dans la même banque ou la banque 0 ; une cible dans une
  autre banque reste une adresse brute dans l'opérande.
- Essayé sur GB. NES, PCE, SMS/GG/SG, MD et WS sont branchés, pas encore vérifiés sur une couverture réelle.
