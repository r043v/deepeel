# Mega Drive : exploration et couverture

Les nombres cités sont des observations de l'outil (machine concrète, RAM à zéro), pas des mesures de matériel.

## Ce qui existe

- **Machine** : le 68000 et le bus de m0boy (`MdFull`), pont `src/mach/mdmach.c`, backend `src/mach/md_machine.c`,
  compilés avec `-DMD_TRACE` (hooks d'instruction, de lecture et d'écriture de `runtime/md_trace.h`).
- **Exploration** : le noyau commun ; pas de moteur propre à la Mega Drive.
- **Cartouche** (`src/core/cart_md.c`) : en-tête `SEGA` à `$100`, nom, région, checksum, vecteurs. Une ROM sans en-tête
  `SEGA` retombe sur le chemin Game Boy.
- **Films** GMV (Gens) et BK2 (`src/platform/md/movie.c`).
- **Registre** (`src/profiles/md.c`) et désassembleur 68000 statique (`src/cpu/m68k/`).

## Utilisation

    deepeel md explore jeu.md [options du noyau] [--tas film] [--entry ADRESSE]
    deepeel md dis jeu.md HEX [n]
    deepeel regs md
    deepeel explore jeu.md        # alias de `md explore`

## Clés ROM

Espace plat : clé = `addr & 0x3FFFFF` (4 Mio au plus), sans `dp_rom_index`. L'exécution hors ROM (RAM, Z80) est comptée
dans `exec_outside`.

## Points de vigilance

- Sur Sonic 1, la boucle de checksum en `$32C` lit presque toute la cartouche : cette lecture ne prouve pas que le jeu
  utilise le contenu.
- Les copies DMA sont commandées par le VDP : une faute peut interrompre le transfert, une plage commandée ne prouve donc
  pas que tous ses octets ont été lus.
- Les instantanés repris au milieu d'une trame reprennent à la ligne enregistrée, sans rejouer le début de trame ni la
  V-int de cette ligne. Une copie adaptée du CPU m0boy est produite au build ; CMake refuse de construire si sa structure
  change.

Synchronisation des films : [SYNC.fr.md](SYNC.fr.md). Recompilation : [RECOMPILATION.fr.md](RECOMPILATION.fr.md).

## Surfaces matérielles (norme §3)

| Surface | État | Exigé |
|---|---|---|
| 68000, VDP + DMA, SSF2 | ✅ | DMA typée par destination VRAM/CRAM/VSRAM |
| YM2612 | ✅ 0.251.17 : écritures observées et **typées par registre sélectionné** (modèle ym_class SMS) — mode/timer, key on/off, DAC (→ samples), DT/MUL, total level, enveloppe, F-number/block, connect/panning ; rapport + fusion jobs | **Type** music ; DAC → samples |
| Z80 son | ◐ 0.251.19 : la **copie ROM→RAM Z80 faite par le driver lui-même** est typée — un store Z80 RAM pendant l'exécution Z80 est attribué à l'octet lu juste avant par la fenêtre de banque `$8000` (`DP_MDZ_COPIED`, le `code-ramcopy` suit) ; les stores de contrôle de fenêtre (`$6000-$7FFF`, remap de page 32 Kio) sont comptés (`z80_bank_writes`). Toujours sans fourches propres (la machine MdFull ne donne pas d'instantané Z80) | Exploration Z80 fourchue (backport m0boy : état Z80 dans le snapshot) |
| Pad | ✅ sondes : 14 motifs par site de lecture (douze 3 boutons, deux 6 boutons) ; catalogue complet opt-in `--pad-full` (256 masques) × `--pad-full6` (×16 X/Y/Z/Mode) | catalogue complet par défaut là où le cap le permet |
| SRAM/EEPROM, mappers > SSF2, SVP, 32X, Sega CD | absents | limites ou libretro |

Chaîne de films (`--tas-dir`, 0.251.19) : `md explore` enchaîne tous les movies
d'un répertoire (tri par proximité du titre, chaque relecture est entière),
la fenêtre `--watch` reste vivante sur toute la chaîne et porte la légende de
la tuile GB mutualisée — `film i/N  nom`, progression `frame/total` (grisée
quand le film a joué jusqu'à son dernier frame), passage automatique au film
suivant. Un summary JSON par film (`<dir>/<i>-<nom>.json`) garde le verdict
`GMV replay: X / Y frames (incomplete)` (désynchronisation = relecture
incomplète).

Tuile référence (0.251.20, le modèle GB `DpRefFeed`) : la fenêtre montre deux
tuiles côte à côte — le replay deepeel (m0boy) et l'émulateur de référence du
banc `md_compare_reference` (ClownMDEmu), qui rejoue le même movie via le
harnais hors dépôt `tools/md_ref_live` (construit par `tools/md_ref_live.sh`)
dans le feed partagé `DEEPEEL_MD_REF_FEED` (`src/explore/md_ref_feed.h`,
seqlock image + compteur d'images). `deepeel md explore --watch` lance le
harnais par film (chemin : `DP_MD_REF_LIVE` sinon `build/md-reference/md_ref_live`)
et le tue au passage au suivant ; chaque tuile a sa propre légende (`film i/N
nom`, `frame/total f/s`, `done` grisée) et son propre compteur f/s — les deux
cœurs tournent à leur rythme, sans gating (l'exploration fourchue n'est pas une
relecture linéaire). 0.251.21 : chaque image est letterboxée à son ratio natif
(320×224 MD, plus d'étirement) ; la découverte `--tas-dir` reconnaît enfin
`.gmv` (la chaîne Sonic MD ne chargeait que le seul `.bk2` des 19 films).

Verdicts de la chaîne Sonic 1 MD terminée (0.251.22, 19 films du répertoire,
observations de l'outil — 16 relectures, 3 refus de chargement) :

| Film | Verdict |
|---|---|
| 1383S-JXQ - Sonic the Hedgehog TAS v2 | 15940 / 65849 trames (incomplète) |
| 1843S-Sonic the Hedgehog (JUE) [!] | 31467 / 60644 trames (incomplète) |
| 1937M-aglar-nozips-sonicthehedgehog | 8440 / 63395 trames (incomplète) |
| 3378S-no_zips_Aglar | 8440 / 63395 trames (incomplète) |
| 3402S-aglar,marzojr-sonicthehedgehog | 54266 / 54266 trames |
| 5702S-Aglar (W REV01) | 34055 / 51166 trames (incomplète) |
| 7988S-Sonic_The_Hedgehog_W_REV01_100 (.bk2) | 60053 / 60053 trames |
| 8563S-Sonic The Hedgehog (USA, Europe) | 5179 / 5179 trames |
| 907S-JXQ - Sonic The Hedgehog TAS | 65946 / 66495 trames (incomplète) |
| 1847S-SonicTasTeam_Sonic1 | 58692 / 58692 trames |
| 2457S-SonicTasTeamAndFuzZerd_Sonic1 | 57104 / 57104 trames |
| 370S-Sonic rercord | 9611 / 9611 trames |
| 3994S-Tee-N-Tee-sonic1 | 14440 / 52049 trames (incomplète) |
| 4348S-improved-…Tee-N-Tee-sonic1 | 51847 / 51847 trames |
| 5906S-Sonic 1 - Over 9000 | 22273 / 56561 trames (incomplète) |
| 1437S-Upthorn&JXQ-S1v3 | 23098 / 65258 trames (incomplète) |

Les 7 relectures complètes (film joué jusqu'à sa dernière image) vont du
mini-film 8563S au 7988S en `.bk2` ; les relectures « incomplètes »
s'arrêtent sur désynchronisation (le film attends un état que la relecture
depuis la mise sous tension ne reproduit pas — les films M/savestate sont
hors de portée par conception). 1937M et 3378S sont les deux variantes du
même TAS aglar sans zips (mêmes comptes 63395/8440, vérifié aux en-têtes) ;
refus : 1179S et 2342S (« GMV uses unsupported additional input »),
3712S (« GMV requires unsupported controllers, PAL, or savestate ») — un
film refusé ne rejoue pas (`src/platform/md/movie.c`).

Banc GG/SMS (0.251.23) : le profil Master System joue maintenant sur l'écran
de la console elle-même — 256×192 natif, plus la fenêtre Game Gear recadrée
160×192 — par une seconde instance du même runtime m0boy compilée
`GG_OUT_WIDTH=256` (symboles préfixés `dp_sms_`, même technique d'espacement
que les instances ×2 ; le chemin d'affichage natif `gg_render_line` est
branché dans le dispatcher de lignes quand `GG_OUT_WIDTH != GG_WIDTH`).
La capture d'écran des deux cœurs est mutualisée (même tampon `Screen`, même
normalisation 5:6:5, même hash — le verdict d'écran compare enfin comme à
comme : les trames de boot SMS sont `screen=same`). La fenêtre de relecture
est générique (`src/gui/watch.c`, commune à tous les bancs de fidélité) :
une tuile par cœur, chaque tampon à son ratio natif (SMS 256×192, GG
160×144, ...), letterbox sans étirement, ×2 sur les petits écrans, légendes
sous chaque tuile (nom trop long élidé au milieu, jamais de débordement sur
la tuile voisine).
