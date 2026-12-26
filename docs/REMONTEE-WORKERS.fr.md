# Remontée des workers vers la fenêtre de campagne (pour le portage GBA et GP32)

État au 26 décembre 2026. Essayé sur Saturn seulement ; le code cité est commun à toutes les plateformes.

## Qui fait quoi

| Élément | Où | Dépend de la plateforme |
|---|---|---|
| Image d'un worker | `core_live_frame` (`src/explore/core_screen.c`) | `DpMachine.render` |
| Tampon partagé | `src/explore/live_buffer.h` (`DpLiveBuffer`, option `--live-buffer`) | non |
| Couverture | fichier de drapeaux par worker, fusionné par le superviseur | non |
| Tuiles | `draw_live` et `read_tile` (`src/explore/auto.c`) : une tuile par emplacement de worker, qui garde sa dernière image | non |
| Journal | `note`, `log_line`, `draw_log` (`auto.c`) | non |
| Départ des runs | `--snap-first` (attract) puis `--from-state` + `--tap-frames` | états rechargeables (voir plus bas) |
| Filtre des états | `worth_a_snapshot` (`core.c`, option `--snap-live`) : refuse un écran uni ou coupé | `render` |
| Charge | `cpu_capacity` (moitié au départ) et retrait d'un run si deux workers de trop pendant 30 s | `wthreads` (2 pour la Saturn, 1 sinon) |

**En GBA et GP32, le point de départ commun est désactivé** (`shared_start` dans `auto.c`) tant que ce qui suit n'est
pas réglé ; les runs y partent de la mise sous tension, sans `--tap-frames`.

## Contrat que la machine doit remplir

- `render(m, argb, cap, &w, &h)` : **retourne non nul en cas de succès**, avec l'image et sa taille. `gba_render` et
  `gp32_render` sont déjà branchés. Attention : `saturn_render`, la fonction bas niveau, retourne 0 en cas de succès ;
  cette confusion a rendu noires toutes les images de l'éclaireur natif.
- `set_input(m, masque)`, et `input_start` / `input_select` si la machine n'utilise pas les bits `DP_IN_*` :
  `--tap-frames` alterne Start et `DP_IN_B1`.
- `state_bytes`, `save`, `load` (et `shot_save` / `shot_load` s'il y en a).

## À vérifier en premier sur GBA et GP32 : les états entre processus

`start.state` est écrit par le worker de l'attract et rechargé par d'autres processus. Or un état GBA ou GP32 ne
contient que des numéros de page : les pages vivent dans `gbapages.bin` / `gp32pages.bin` **sous le `--state-dir` de
chaque worker** (`dp_pages_open`, `src/platform/gp32/pages.c`), et ce magasin n'a aucune protection contre deux
écrivains. Lu dans le code, pas essayé : un tel état relu par un autre worker désignerait de mauvaises pages.

Pistes, à choisir après avoir constaté le comportement :

- `start.state` et les snapshots de campagne en format portable (`shot_save`, que la GP32 a ; la GBA n'en a pas) ;
  aujourd'hui `write_snapshot` est appelé avec `portable = 0` pour `--snap-first` ;
- ou un état autonome qui emporte ses pages.

Regarder aussi comment les snapshots de profondeur existants (`--snap-dir`) se rechargent sur ces deux plateformes.

## Branchement dans `auto.c`

- `--snap-first` est donné à la tâche attract tant que `<sortie>/start.state` n'existe pas.
- `stk.await_start` retient les runs au hasard depuis le démarrage, 120 s au plus.
- Ensuite ils reçoivent `--from-state start.state --tap-frames 600`.
- `--snap-live` est donné aux films et aux runs ; en campagne, seuls les gains d'un run produisent un état.

## Contrôle attendu

Lancer une campagne de deux à trois minutes et vérifier : des tuiles stables et non noires ; `<sortie>/start.state`
présent ; des fichiers dans `data/*/snaps` ; des runs qui partent de ces états **et affichent la bonne scène** ;
`ctest` complet. Pour une fenêtre d'essai : `Xvfb :88`, `SDL_VIDEODRIVER=x11`, `SDL_AUDIODRIVER=dummy`.
