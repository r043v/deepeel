# Critère d'écran de `desync run`

Une différence d'octet en RAM ne prouve pas une désynchronisation : ce qui compte est de savoir si l'écran du
jeu diffère de celui de l'oracle. `desync run` compare donc, trame par trame, deux flux d'écran.

## Flux DSC1

Chaque côté (le candidat deepeel, l'oracle) ajoute ses trames à un fichier :
`"DSC1"`, puis des enregistrements `{ u32 trame, u16 largeur, u16 hauteur, largeur×hauteur pixels RGB565 petit-boutiste }`.
Écrivain commun : `src/core/dsc1.h`. Les producteurs : le noyau deepeel (`desync_src.c`, `core.c`), le harnais
bsnes (`tools/bsnes_native/harness.cpp`), le harnais Snes9x 1.43 rr (`tools/snes9x_ref/harness.cpp`, `DEEPEEL_SCREEN_OUT`/`DEEPEEL_SCREEN_EVERY`, essayé le 2026-12-03 sur Illusion of Gaia en `--boot` : 12 enregistrements 256×224, image non vide dès que le jeu affiche), le script Lua `fceux_dsy.lua` et `bizhawk_dsy`.

**Pas encore de flux d'écran :** `lsnes_dsy.lua` (lsnes absent de ce poste, non essayé), EmuHawk SNES sous Wine, et `lr-reference` (écrit, jamais essayé sur un film réel).

## Variables d'environnement

| Variable | Rôle |
|---|---|
| `DEEPEEL_SCREEN_OUT=FICHIER` | active la production d'un flux d'écran vers ce fichier |
| `DEEPEEL_SCREEN_EVERY=N` | écrit une trame sur N (défaut 1) |
| `DEEPEEL_SCREEN_PCT` | seuil en % de pixels différents (défaut 5) |
| `DEEPEEL_SCREEN_TOL` | tolérance par canal RGB (défaut 16) |
| `DEEPEEL_SCREEN_REMAP=0` | désactive la comparaison « à renommage de couleurs près » |

## Options de `deepeel desync run`

- `--screen-every N` : un flux d'écran toutes les N trames ; `0` désactive, `-1` (auto) écrit chaque trame
  jusqu'à 20 000 trames puis une sur dix.
- `--screen-pct P` : une trame est « écartée » quand au moins P % de ses pixels diffèrent de plus de la tolérance.
- `--screen-tol T` : écart toléré par canal avant qu'un pixel compte.

## Règles de comparaison

- Les deux flux sont joints par numéro de trame.
- Images de même taille : comparaison pixel à pixel, **à un renommage de couleurs près** (un même indice de
  couleur s'affiche en RGB différents selon le cœur, par exemple la palette NES) ; `DEEPEEL_SCREEN_REMAP=0`
  compare les valeurs RGB elles-mêmes.
- Images de tailles différentes (panneau LCD mis à l'échelle contre un oracle natif) : comparaison sur une
  grille grossière de 16×12 moyennes de blocs, tolérance 32, car l'échantillonnage ponctuel et la moyenne
  diffèrent sur chaque bord.
- Verdict : moins de 3 trames écartées consécutives = bruit (vert) ; au moins 30 consécutives = divergence réelle
  (rouge) ; entre les deux, intermédiaire.

## Image native NES

Le cœur NES rend l'image native 256×240 pendant la fenêtre `watch`, de sorte que la comparaison avec un oracle
natif se fait à taille égale (renommage de couleurs compris) et non sur la grille grossière.

Constantes : `src/core/screencmp.h`.
