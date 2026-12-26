# deepeel

*English version: [README.md](README.md).*
[Installation et compilation sous Windows](docs/WINDOWS.fr.md)


![deepeel](deepeel.live.coverage.png)

deepeel découvre la **couverture** des ROMs de manière générique : il exécute
la ROM dans la machine correspondante du dépôt **m0boy** (embarquée comme
dépendance `M0BOY_DIR`), consigne tout (octets exécutés, lectures de données
ROM, accès registres, copies ROM→VRAM/RAM, changements de banque) et produit
carte, rapport et export de couverture — même fenêtre SDL2, même noyau
d'exploration (`src/explore/core.c`), mêmes sorties pour toutes les
plateformes.

## Méthodes

- **Recherche statique** : désassemblage, provenance des sauts indirects
  (tables de pointeurs), détection de données.
- **Replay TAS** : rejeu d'un film TAS (vmv/vbm/bk2/gbm/fm2/gmv/log, `.smv`
  pour SNES, `.bkm` pour Saturn) ; métadonnées obligatoires depuis l'API
  TASVideos (`deepeel tasdb`).
- **Replay humain** : sessions jouées, instantanés relançables.
- **Play random** : exploration autonome à fourches — les deux issues de
  chaque conditionnel, forks d'IRQ, dédup d'états, éviction par contexte,
  anti-boucles bornées et rapportées (spool disque, `--resume`).
- Campagnes multi-ROMs (`tools/scan_all.py`) et ponts machines externes
  (libretro, BizHawk).

## Plateformes sources supportées

GB/GBC · SNES · NES · PC Engine · Mega Drive · SG-1000 / Master System /
Game Gear · MSX · Neo Geo Pocket · WonderSwan · GP32 · Game Boy Advance · Neo Geo MVS · Saturn ·
DOS.

Sur les parcours recompilés mesurés, le coût passe de 46,35 à 35,29
instructions x86 par pas sur GP32 et de 83,57 à 60,29 sur GBA,
périphériques compris. Le rendu GBA reste logiciel.
Voir le [bilan ARMv4T](docs/platform/gp32/ARMv4T.fr.md) et le
[plan du rendu GBA natif Vulkan](docs/platform/gp32/PLAN-GBA-VULKAN.fr.md).

## Construction

```bash
cmake -G Ninja -B build . -DBUILD_TESTS=ON
ninja -C build
ctest --test-dir build --output-on-failure
```

SDL2 est optionnel (`-DBUILD_GUI=OFF` pour s'en passer).

L'optimisation au lien (LTO) est activée sur tout l'arbre quand la chaîne
d'outils la supporte, machine GB m0boy générée comprise ; les runtimes dont
les symboles sont renommés par objcopy (`*_raw`) restent des objets ordinaires.
Une construction profil-guidée entraîne chaque machine sur une ROM réelle :

```bash
cmake -DROM=jeu.gb[;md.gen;nes.nes;...] -P cmake/pgo.cmake   # -> build-pgo/deepeel
```

## Usage

```bash
deepeel jeu.gb         # le système vient du fichier (extension puis en-tête)
deepeel explore rom.gb --tas film.bk2 --watch 10 --mapwin 2
deepeel saturn explore jeu.cue --bios-hle us-1.00a
deepeel lr explore core.so rom.sfc
deepeel map rom.gb     # carte statique seule
deepeel dis rom.gb 2:4000 12
```

Les sorties vont dans `<nom>.deepeel/` : carte PNG, `.txt`, `.json`, `.cov`
et `state/` (reprise automatique, SIGINT compris). Le run s'arrête à
l'épuisement, sur SIGINT, ou après 15 minutes sans nouvel octet de ROM.

## deepeel desync

Outil complet de recherche de **déviance** entre plusieurs sources
d'émulation : il rejoue la même entrée (film, session) sur plusieurs machines
— m0boy, cœurs libretro, BizHawk, patches d'émulateurs fournis dans `tools/`
— et compare leurs états pas à pas pour localiser la première divergence
(lecture, registre, timing). Utilisé pour valider les machines m0boy et les
profils de compatibilité (`deepeel compat`).

Les captures utilisent le format **DSY3** : un enregistrement de trame toutes
les `interval` trames (blocs mémoire complets — un bloc par domaine de la
machine, plus des `events` de 16 octets par IRQ/DMA/changement de
banque/écriture de registre), et entre deux enregistrements seulement les
plages d'octets modifiées depuis le précédent ; le lecteur reconstruit
toujours les blocs complets, les comparateurs ne voient pas la différence
(une nouvelle plateforme ne déclare que ses domaines). `deepeel desync pack`
réécrit n'importe quelle capture (DSY1/DSY2, y compris les dumps
Lua/C#/Python des émulateurs de référence) dans cette disposition ;
`desync log` compare des journaux d'événements ordonnés (commandes CD, IRQ)
et `desync image` extrait les trames vidéo RGB888 pour apparier deux
exécutions trame par trame. Pour la synchronisation d'un TAS, les **patches
de compatibilité** (`profiles/compat/`, patches d'émulateurs dans `tools/`)
entre m0boy et l'émulateur source du film TAS sont appliqués : le rejeu doit
accepter le film comme son émulateur d'origine l'a fait (modes frontière
`snes9x`, `lsnes-v085`, `bsnes-v087-randomized` pour la SNES, et les profils
par émulateur de `deepeel compat`).

## m0boy

deepeel est lié à [m0boy](https://github.com/r043v/m0boy), le multi-émulateur et
recompilateur : il fournit les machines embarquées (`M0BOY_DIR`) et **exploite
les couvertures** produites par deepeel (`.cov`, cartes PNG, code en RAM)
pour guider sa recompilation — voir
[docs/m0boy-consommation.fr.md](docs/m0boy-consommation.fr.md). La boucle se
ferme avec [gm0](https://github.com/r043v/gm0), qui rejoue les firmwares et
enregistre les sessions qui étendent la couverture suivante.

## Documentation

La norme de couverture commune à toutes les plateformes est
[docs/COUVERTURE.fr.md](docs/COUVERTURE.fr.md) ; chaque plateforme a sa page
dans `docs/` (`GB.fr.md`, `platform/saturn/MATERIEL.fr.md`…), le bilan des techniques essayées
est [docs/CATALOGUE.fr.md](docs/CATALOGUE.fr.md), le comparatif des campagnes
[docs/COMPARATIF.fr.md](docs/COMPARATIF.fr.md).

## Layout

- `src/core/` — formats, cartouches, films TAS, désync, profils émulateurs.
- `src/cpu/` — décodeurs statiques (sm83, z80, m6502, m68k, tlcs900, v30mz).
- `src/mach/` — pont vers les machines m0boy embarquées.
- `src/platform/<sys>/` — registre matériel par plateforme.
- `src/explore/` — moteur à fourches, dédup, frontière/spool, arbre commun.
- `src/report/`, `src/gui/` — rapports et fenêtres SDL2.
- `tools/`, `profiles/`, `tests/`, `docs/` — campagnes, profils de
  compatibilité, fixtures générées (aucune ROM dans le dépôt), documentation.

Projet volontairement et massivement vibe codé (GLM, Claude, GPT), guidé et
testé par r043v. Le projet a pris source depuis [gbrecomp](https://github.com/arcanite24/gb-recompiled).
