# deepeel

*English version: [README.md](README.md).*

![deepeel](deepeel.live.coverage.png)

**deepeel découvre ce que le code d'une ROM est vraiment.** Il fait tourner le jeu dans la machine
correspondante de [m0boy](https://github.com/r043v/m0boy), consigne tout ce qui se passe (octets exécutés,
lectures de données, accès aux registres, copies ROM→VRAM/RAM, changements de banque) et produit une carte, un
rapport et un fichier de couverture que m0boy compile en programme natif. Même fenêtre, même noyau d'exploration
et mêmes sorties sur toutes les plateformes.

```bash
deepeel jeu.gb             # de la ROM au binaire recompilé pour cet ordinateur
```

## Niveau par plateforme

<!-- levels:begin (tools/readme_levels.py in deepeel) -->

Ces pourcentages sont une **grille de maturité**, et non la part du code d'un jeu qui est découverte ou compilée : ce total est inconnu et change d'un jeu à l'autre. Chaque critère pèse autant. ● fait, avec un test ou un rejeu documenté · ◐ partiel · ○ absent · — sans objet (hors calcul).

| Plateforme source | Couverture | Recompilation |
|---|---:|---:|
| Game Boy | 90 % | 100 % |
| Game Boy Color | 100 % | 70 % |
| NES | 90 % | 100 % |
| SNES | 70 % | 80 % |
| SG-1000 | 60 % | 100 % |
| Master System | 80 % | 100 % |
| Game Gear | 80 % | 100 % |
| MSX1 | 60 % | 100 % |
| PC Engine | 70 % | 100 % |
| PC Engine CD | 60 % | 60 % |
| Mega Drive | 90 % | 100 % |
| Neo Geo MVS | 100 % | 80 % |
| Neo Geo Pocket | 80 % | 80 % |
| WonderSwan | 90 % | 80 % |
| Vectrex | 67 % | 60 % |
| Saturn | 80 % | 70 % |
| Game Boy Advance | 80 % | 60 % |
| GP32 | 33 % | 30 % |
| DOS | 67 % | 40 % |
| META firmware (Cortex-M0+) | 67 % | 60 % |
| Pokitto firmware (Cortex-M0+) | 67 % | 40 % |
| PICO-8 (Lua) | — | 62 % |
| **Ensemble** | **75 %** | **76 %** |

### Couverture

| Plateforme source | Exploré | Carte relue sans manque | Éclaireur natif | Films TAS | Film synchrone | % |
|---|:---:|:---:|:---:|:---:|:---:|---:|
| Game Boy | ● | ● | ● | ● | ◐ | 90 % |
| Game Boy Color | ● | ● | ● | ● | ● | 100 % |
| NES | ● | ● | ● | ● | ◐ | 90 % |
| SNES | ● | ● | ○ | ● | ◐ | 70 % |
| SG-1000 | ● | ● | ○ | ● | ○ | 60 % |
| Master System | ● | ● | ● | ● | ○ | 80 % |
| Game Gear | ● | ● | ● | ● | ○ | 80 % |
| MSX1 | ● | ● | ○ | ● | ○ | 60 % |
| PC Engine | ● | ● | ○ | ● | ◐ | 70 % |
| PC Engine CD | ● | ● | ○ | ● | ○ | 60 % |
| Mega Drive | ● | ● | ● | ● | ◐ | 90 % |
| Neo Geo MVS | ● | ● | ● | ● | ● | 100 % |
| Neo Geo Pocket | ● | ● | ● | ● | ○ | 80 % |
| WonderSwan | ● | ● | ● | ● | ◐ | 90 % |
| Vectrex | ● | ● | ○ | — | — | 67 % |
| Saturn | ● | ○ | ● | ● | ● | 80 % |
| Game Boy Advance | ● | ○ | ● | ● | ● | 80 % |
| GP32 | ● | ○ | ○ | — | — | 33 % |
| DOS | ● | ● | ○ | — | — | 67 % |
| META firmware (Cortex-M0+) | ● | ● | ○ | — | — | 67 % |
| Pokitto firmware (Cortex-M0+) | ● | ● | ○ | — | — | 67 % |
| PICO-8 (Lua) | — | — | — | — | — | — |

### Recompilation

| Plateforme source | Natif vérifié | Mode portage | Coût surveillé | Vulkan | Console portable | % |
|---|:---:|:---:|:---:|:---:|:---:|---:|
| Game Boy | ● | ● | ● | ● | ● | 100 % |
| Game Boy Color | ● | ◐ | ● | ● | ○ | 70 % |
| NES | ● | ● | ● | ● | ● | 100 % |
| SNES | ● | ● | ● | ● | ○ | 80 % |
| SG-1000 | ● | ● | ● | ● | ● | 100 % |
| Master System | ● | ● | ● | ● | ● | 100 % |
| Game Gear | ● | ● | ● | ● | ● | 100 % |
| MSX1 | ● | ● | ● | ● | ● | 100 % |
| PC Engine | ● | ● | ● | ● | ● | 100 % |
| PC Engine CD | ● | ○ | ● | ● | ○ | 60 % |
| Mega Drive | ● | ● | ● | ● | ● | 100 % |
| Neo Geo MVS | ● | ● | ● | ● | ○ | 80 % |
| Neo Geo Pocket | ● | ● | ● | ● | ○ | 80 % |
| WonderSwan | ● | ● | ● | ● | ○ | 80 % |
| Vectrex | ● | ○ | ● | ○ | ● | 60 % |
| Saturn | ● | ● | ◐ | ● | ○ | 70 % |
| Game Boy Advance | ● | ◐ | ◐ | ● | ○ | 60 % |
| GP32 | ● | ○ | ◐ | ○ | ○ | 30 % |
| DOS | ● | ○ | ● | ○ | ○ | 40 % |
| META firmware (Cortex-M0+) | ● | ○ | ● | ○ | ● | 60 % |
| Pokitto firmware (Cortex-M0+) | ● | ○ | ● | ○ | ○ | 40 % |
| PICO-8 (Lua) | ◐ | — | ● | ○ | ● | 62 % |

**Couverture** (deepeel) : la machine tourne et s'explore par fourches ; le recompilateur relit la carte exportée et ne laisse aucune
instruction à interpréter sur les fixtures ; les campagnes recompilent le jeu et le font explorer ; les films TAS
de la plateforme s'ouvrent ; un film de référence se rejoue en synchro (● jusqu'au bout, ◐ sur une partie).

**Recompilation** (m0boy) : code natif comparé à l'interpréteur ou à une machine de référence ; mode portage
testé (le jeu comme programme C plutôt que machine émulée) ; instructions hôte par instruction invitée
surveillées par CTest ; rendu Vulkan ; console portable en plus du PC.

<!-- levels:end -->

## Comment il explore

- **Analyse statique** : désassemblage, provenance des sauts indirects (tables de pointeurs), détection des
  données.
- **Rejeu TAS** : films TASVideos (vbm, bk2, fm2, gmv, smv…), dont les métadonnées viennent de l'API TASVideos
  (`deepeel tasdb`).
- **Rejeu humain** : sessions jouées et instantanés relançables.
- **Exploration autonome** : les deux issues de chaque conditionnel, forks d'IRQ, déduplication des états,
  boucles bornées et comptées, file sur disque et `--resume`.
- **Éclaireur natif** : quand la couverture plafonne, le jeu est recompilé avec ce qui a été trouvé et joué en
  natif ; ce qu'il doit encore interpréter revient dans l'exploration.

## Construire

```bash
cmake -G Ninja -B build . -DBUILD_TESTS=ON
ninja -C build
ctest --test-dir build --output-on-failure
```

m0boy est nécessaire (`-DM0BOY_DIR=`, `../m0boy` par défaut). SDL2 est facultative (`-DBUILD_GUI=OFF`). Une
construction guidée par profil entraîne chaque machine sur une vraie ROM de chaque plateforme :

```bash
cmake -DROM="rom.gb;md.gen;nes.nes" -P cmake/pgo.cmake   # -> build-pgo/deepeel
```

## Utiliser

```bash
deepeel jeu.gb                      # campagne, puis recompilation et entraînement du binaire
deepeel jeu.gb --time 180           # couverture écourtée à 3 minutes
deepeel jeu.gb --no-build           # couverture seule, jusqu'à épuisement ou Ctrl-C
deepeel explore rom.gb --tas film.bk2 --watch 10 --mapwin 2
deepeel saturn explore jeu.cue --bios-hle us-1.00a
deepeel lr explore core.so rom.sfc  # à travers un cœur libretro
deepeel map rom.gb                  # carte statique seule
deepeel dis rom.gb 2:4000 12
```

`deepeel jeu.gb` mène une campagne (films TAS quand TASVideos en a, mode démonstration, appuis aléatoires
repartant d'instantanés) dans `<nom>.deepeel/`, puis recompile le jeu dans `<nom>.deepeel/build/`. Elle s'arrête
à l'épuisement, sur Ctrl-C ou fermeture de la fenêtre, après `--time` secondes, ou après 15 minutes sans nouvel
octet de ROM. `--tas` prend un fichier de film ou un identifiant TASVideos (`5863M`, `9135S`) ; un film d'une
autre console ou d'une autre ROM est refusé (`--tas-any-rom` passe outre pour la ROM).

Un binaire généré lancé avec `M0_COVERAGE=1` écrit ce qu'il a dû interpréter ; le `deepeel ROM` suivant le
relit et la construction suivante le compile.

DOS fait exception : `deepeel PROGRAMME.EXE` publie un hôte natif qui interprète le programme. Le recompilateur
x86 de m0boy s'emploie pour l'instant à part.

## deepeel desync : traquer les divergences

La même entrée (film ou session) est rejouée sur plusieurs machines (m0boy, cœurs libretro, BizHawk, patchs
d'émulateurs de `tools/`) et leurs états sont comparés pas à pas jusqu'au premier écart : lecture, registre,
timing. Il valide les machines m0boy, les binaires recompilés et les profils de compatibilité (`deepeel compat`).

Les captures utilisent le format **DSY4** (`desync/`, intégré ; `-DDESYNC_DIR=` pour un autre emplacement) :
blocs mémoire complets par domaine à intervalles, seules les plages modifiées entre deux, et des événements de
16 octets (IRQ, DMA, banque, écriture de registre). `desync align` trouve le décalage de trames entre deux
captures, `desync log` compare des journaux d'événements ordonnés, `desync image` extrait les images.

## Documentation

La [norme de couverture](docs/COUVERTURE.fr.md), les [conventions des plateformes](docs/CONVENTIONS-PLATEFORMES.fr.md)
et leur [état](docs/CONFORMITE-PLATEFORMES.fr.md), l'[index](docs/README.md), les
[techniques essayées](docs/CATALOGUE.fr.md), les [émulateurs des films](docs/EMULATEURS.fr.md) et
l'[interface avec m0boy](docs/m0boy-consommation.fr.md).

## Organisation

- `src/core/` — formats, cartouches, films TAS, profils d'émulateurs.
- `src/cpu/`, `src/mach/` — décodeurs statiques et pont vers les machines m0boy.
- `src/platform/<système>/`, `src/profiles/` — registres matériels et profil de campagne de chaque plateforme.
- `src/explore/` — noyau d'exploration et campagnes.
- `desync/`, `src/report/`, `src/gui/` — comparaison, rapports, fenêtres.
- `tools/`, `profiles/`, `tests/`, `docs/` — outils, profils de compatibilité, fixtures générées.

Aucune ROM, aucun BIOS ni sortie de jeu dans ce dépôt.

deepeel est volontairement et massivement vibe codé (GLM, Claude, GPT), guidé et testé par r043v. Il est parti de
[gbrecomp](https://github.com/arcanite24/gb-recompiled). MIT, voir [LICENSE](LICENSE).
