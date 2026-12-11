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
- Une cible dans la fenêtre commutable est étiquetée dans la banque de l'appelant si elle y porte une instruction,
  sinon dans chaque banque dont la couverture y a une instruction (le code de la banque fixe ne nomme pas sa cible).
- Essayé sur GB. NES, PCE, SMS/GG/SG, MD et WS sont branchés, pas encore vérifiés sur une couverture réelle.

## Un drapeau de la commande normale

`deepeel ROM --dasm` est la campagne normale (exploration, construction) suivie du listing. `deepeel dasm ROM` en est
l'alias. La campagne écrit `<sortie>/<nom>.state` (version de deepeel, `running`, `interrupted` ou `complete`) :

- même version, `complete` : rien à explorer, le listing est produit tout de suite ;
- même version, interrompue ou tuée : la campagne reprend là où la pile enregistrée l'a laissée ;
- autre version : la pile est mise de côté (`stack.tsv.<version>`) et tout est exploré de nouveau, par-dessus la
  couverture déjà trouvée.

Le listing va dans `<sortie>/<nom>.dasm/` (`bank_NN.asm`, `index.asm`). Avec `--cov FILE` (un `.cov` ou la carte `.png`),
`deepeel dasm ROM --cov FILE [-o OUT.asm | --split DIR] [--notes F] [--review F]` ne lance rien.
