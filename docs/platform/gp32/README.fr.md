# GP32 (Samsung S3C2400X01, ARM920T) — 0.446.0

**GP32 — démarrage direct obligatoire.** Charger le jeu en HLE, sans yAnl,
sans navigation dans un lanceur et sans état hérité d’un firmware.
Les anciens parcours et leurs chiffres sont archivés. Suivre le
[protocole direct](ARMv4T.fr.md#jalon-56) pour toute nouvelle mesure.

**Reprise après effacement du contexte** — commencer par le
[contexte permanent GBA/GP32](PLAN.fr.md#contexte-permanent) et les consignes
d’arrêt du plan, puis le [journal des essais](ARMv4T.fr.md#jalon-58).


La machine est le runtime GP32 de m0boy (`targets/gp32/runtime`) : interpréteur
ARM920T (ARM et Thumb, MMU), SoC S3C2400X01, firmware HLE ou BIOS réel,
SmartMedia et EEPROM. deepeel l'embarque comme dépendance (`M0BOY_DIR`) et la
pilote par le noyau d'exploration commun.

La version courante de deepeel active le nouveau cœur ARMv4T de m0boy
pour l’analyse et l’exécution. Le profil ARM920T conserve l’interface
mémoire GP32 (MMU, caches et CP15). Le runtime, les pages AOT et leurs
reprises utilisent le cœur ARMv4T original depuis le jalon 22. Les
projets PC sans couverture l’embarquent aussi depuis le jalon 23.
La consigne du propriétaire exclut toute reprise de code externe ou
des anciens interpréteurs pour le CPU.
Le [journal ARMv4T](ARMv4T.fr.md) détaille les validations
et le travail restant pour les profils ARM920T et ARM7TDMI.

Les chiffres de cette page sont des observations de l'outil sur cette machine
émulée, pas des mesures sur console.

## Performances ARM et vidéo GBA

Le [jalon 57](ARMv4T.fr.md#jalon-57) conserve le modèle fidèle avec ou
sans `M0_ARM_PORT_CLOCK`. Cette option regroupe les décomptes de cycles.
Le [portage natif](../../RECOMPILATION-PORTAGE.fr.md) reste à réaliser.

Sur les anciens parcours AOT, Pinball Dreams a atteint 35,29 instructions
x86 par pas (−23,9 %) et Super Mario Advance 2 atteint 60,29 (−27,9 %).
Le chiffre GP32 précède le démarrage direct HLE et ne mesure pas le jalon 57.
Aucun repli sur ces parcours. Le calcul du préchargement GBA et les doubles
attentes GP32 utilisent les échéances matérielles. Le PPU GBA logiciel
collecte les priorités pendant le dessin des sprites. Le [plan Vulkan](../gba/PLAN-GBA-VULKAN.fr.md)
détaille le port GPU et les réductions encore à mesurer côté ARM.

## Usage

```sh
deepeel jeu.fxe                       # exploration dans jeu.deepeel/
deepeel gp32 explore jeu.zpk --jobs auto --max-time 600 --code jeu.code
deepeel gp32 explore jeu.gxb --bios FW157E.BIN --jobs auto
deepeel gp32 explore FW157E.BIN --card ./carte --random 64   # firmware seul et sa carte
deepeel regs gp32                     # registre matériel
```

Applications reconnues : `.fxe`, `.gxb`, `.zpk`. Un dump de firmware de
512 Kio donné à la place de l'application démarre depuis son vecteur de reset
(passer par `gp32 explore`, l'extension n'est pas détectée).

Il n'existe pas de film TAS pour cette console ici : `deepeel APP` ne lance donc
pas la campagne multi-processus des autres plateformes, mais une seule
exploration avec fermeture statique et 64 sessions à manette aléatoire.

### Options propres à la GP32

| Option | Effet | Défaut |
|---|---|---|
| `--bios F` | BIOS réel de 512 Kio à la place du HLE | HLE |
| `--card F` | image SmartMedia ou dossier | ce que contient le paquet ZPK |
| `--card-readonly` | protège la carte en écriture | écriture dans une copie par état |
| `--cpi N` | cycles FCLK par instruction : fixe le nombre d'instructions par trame | 16 |
| `--probe-frames N` | durée exacte de la sonde de démarrage | 120 trames (600 avec BIOS) |
| `--image auto\|payload\|snapshot` | image indexée par la couverture | `auto` |
| `--image-out F` | écrit cette image | `<code>.image.bin` avec `--code` |
| `--code F` | liste des plages classées, avec le mode ARM ou Thumb | — |
| `--entry A` | racine supplémentaire en SDRAM (adresse impaire : Thumb) | — |
| `--irq-cap N` | fourches d'interruption par source (0 : sans plafond) | 512 |
| `--spec` | désassemblage spéculatif des trous | désactivé |

Les options du noyau (`--jobs`, `--max-time`, `--max-total`, `--max-steps`,
`--state-dir`, `--resume`, `--unbounded`, `--random`, `--watch`, `--map`,
`--text`, `--summary`, `--cov`…) s'appliquent. Pour couper les sessions jouées :
`--random 0 --attract-frames 0`.

## Image de référence

Les adresses ROM des autres plateformes n'ont pas d'équivalent : le code
s'exécute en SDRAM. La couverture est donc indexée sur une **image** construite
au démarrage, par une sonde de quelques secondes émulées :

- **loaded executable** : l'exécutable tel que le chargeur le pose à
  `0x0c000000` ;
- **SDRAM snapshot** : la SDRAM après la sonde, choisie si plus de 5 % des
  instructions sondées sortent de l'exécutable chargé (code recopié,
  décompressé ou généré), ou avec un BIOS. Le BIOS est alors ajouté à la suite.

Les fonctions de service du firmware HLE, en haut de la SDRAM
(à partir de `0x0c79c000`), ne comptent pas comme code de l'application.

**Applications auto-décompressées.** Tant que la sonde n'a vu que moins de
1024 instructions distinctes, elle se prolonge (jusqu'à 400 millions
d'instructions) ; au-delà de ce seuil elle ouvre une nouvelle fenêtre sur le
code décompressé. La routine de décompression, souvent écrasée par ce qu'elle
produit, reste dans l'image sous la forme exécutée. `--probe-frames` désactive
cette prolongation.

Le code exécuté hors de l'image est compté (`exec_outside`).

## Exploration

- Les deux issues de chaque conditionnel, y compris les instructions ARM
  conditionnelles et les blocs Thumb ; le solveur de condition écrit les pages
  de l'état.
- Sauts calculés et tables de sauts petit-boutistes, fermeture des registres.
- Fourches d'interruption sur les 32 sources, plafonnées par source ; la
  saturation est rapportée.
- Sessions attract et aléatoires **allégées** (sans fourches) : elles vont bien
  plus loin dans l'application, les chemins forkés partent de leurs états.
- `visits_per_pc` vaut 4 000 000 : effacer ou décompresser des mégaoctets et
  attendre une trame sont des boucles de plusieurs millions d'itérations.
- Un état de machine contient le SoC et des identifiants de pages de 1 Kio
  adressées par leur contenu (`gp32pages.bin` dans le répertoire d'état), ce qui
  permet `--state-dir` et `--resume` sans stocker 8 Mio par état.

## Registre matériel

170 entrées (contrôleur mémoire, interruptions, DMA, horloges, LCD et palette,
UART, timers, USB, watchdog, I²C, IIS, GPIO et manette, RTC, ADC, SPI, MMC) et
31 sources d'interruption. **Sous HLE, une application touche très peu de
registres** (souvent 0 à quelques-uns) : le firmware est simulé en dessous. La
couverture du matériel se fait avec un BIOS réel.

Le rapport ajoute les **références statiques** : un balayage linéaire de l'image
(ARM et Thumb) suit les constantes chargées dans les registres du processeur et
note les adresses matérielles lues ou écrites par du code, exécuté ou non. Trois
lignes `gp32:` en sortent : le nombre de registres référencés et couverts par
l'un ou l'autre moyen, ceux référencés mais jamais touchés, et ceux ni touchés
ni référencés. C'est une indication : le balayage ne suit pas les adresses
calculées à l'exécution.

Le test `core_gp32` vérifie qu'un programme synthétique qui lit les 170 adresses
du registre les fait toutes apparaître (170 / 170). Il a révélé que le bloc
USB hôte (OHCI) manquait au runtime m0boy ; il y est désormais conservé comme
mémoire, sans port connecté.

## Shots : instantanés PNG

Depuis la 0.446.0, les instantanés de la GP32 (`--snap-dir`, `--save-frames`)
sont des **shots** : un PNG 320×240 de l'écran du jeu qui embarque l'état complet
de la machine, carte SmartMedia comprise (bloc `gpSt` compressé, environ 8 à
12 Mo par fichier pour une carte de 32 Mo). Le format est celui du runtime m0boy :

- un shot fait par le jeu (touche F5 ou menu) relance une exploration avec
  `--from-state shot.png` ;
- un instantané de deepeel se charge dans le jeu (argument, glisser-déposer),
  pour continuer à la main depuis ce point.

Le shot n'est accepté que pour la même application chargée. `--card` doit donner
une carte de la même taille que celle du shot. Un ancien instantané `.state` se
convertit avec `--from-state S --resave S.png` (aucune exploration ; le
répertoire d'état et la carte d'origine sont nécessaires, et la disposition de la
machine doit être celle de ce binaire). Travailler sur une copie du répertoire
d'état : la conversion peut y ajouter des pages.

## Sorties pour la recompilation

`--code F` écrit :

```
# deepeel gp32 code v1: offset length class(natural|forced|static|inferred|data) mode(arm|thumb|-)
base 0c000000
image <taille> <sha1>
bios <offset> 00000000          (avec BIOS : à partir de cet offset, la ROM à l'adresse 0)
<offset> <longueur> <classe> <mode>
```

Les offsets et longueurs sont en hexadécimal, relatifs à l'image écrite à côté
(`F.image.bin`). La classe dit comment la plage est connue : exécutée par un
chemin naturel, par un chemin forcé (spéculatif), prouvée ou suivie
statiquement, inférée, ou lue comme donnée.

Le recompilateur de m0boy consomme ces fichiers : `m0recomp jeu.fxe --target pc
--coverage jeu.code -o sortie` produit un projet natif (code recompilé à
l'avance, interpréteur en repli) ; voir `docs/platform/gp32/README.fr.md` de m0boy.

## Observations (build du 26 novembre 2026, 14 explorateurs)

| Cas | Durée | Octets naturels | Statiques seuls | Registres touchés |
|---|---|---|---|---|
| Pinball Dreams (FXE), HLE | 120 s | 28 244 | 4 114 | 22 / 170 |
| 11 titres ZPK et FXE, HLE | 10 s | 14 646 à 32 084 | — | — |
| gdlTest, BIOS 1.57E | 30 s | 25 886 | 14 374 | 68 / 170 |
| BIOS 1.57E seul | 60 s | 40 988 | 36 748 | 80 / 170 |
| BIOS 1.57E et carte de Little Wizard | 90 s | 64 664 | 46 216 | 81 / 170 |

## Observations de la campagne matérielle (BIOS 1.57E, 10 explorateurs)

30 explorations : BIOS seul (90 s), BIOS et cinq cartes (60 s), firmware yAnl
(60 s), onze paquets ZPK en HLE puis avec BIOS (25 s chacun), avec 64 sessions à
manette aléatoire ; puis le BIOS en fourches seules
(`--random 0 --attract-frames 0`, 150 s).

| Mesure | Registres |
|---|---|
| Touchés à l'exécution (union) | 84 / 170 |
| Référencés par le code mais jamais touchés dans tous les cas | 5 |
| Ni touchés ni référencés | 81 |

Sur le BIOS, les sessions seules et les fourches seules se complètent : les
premières couvrent plus d'octets (46 744 naturels contre 14 288 naturels et
17 952 forcés), les secondes atteignent 3 registres que rien d'autre n'avait
touchés (IICCON, IICDS, IICSTAT). Avec `--random 64`, les sessions occupent tout
le temps d'une exploration courte et aucune fourche n'est traitée : prévoir un
`--max-time` plus long, ou les deux passes.

Les 81 ni touchés ni référencés sont surtout la RTC (17), l'UART et le SPI (20),
les registres DMA d'état et ceux des canaux 0 et 1 (16), les timers (9), le GPIO
(6) et les tables de la palette LCD (5) : aucun logiciel testé n'y accède. Seul
le programme synthétique du test les exerce.

## Limites connues

- Avec un BIOS, le lancement direct d'une application ne fonctionne pas pour
  toutes : Pinball Dreams et Little Wizard restent bloqués dans la ROM (le
  runtime m0boy seul se comporte de même). La sonde l'annonce ; la couverture
  porte alors sur le firmware. L'exploration depuis le firmware avec la carte
  atteint davantage de code, sans garantie que le titre soit lancé.
- Les horloges du modèle sont approximatives. Le runtime émule le watchdog,
  le calendrier et l'alarme de la RTC (date de départ fixe, pour rester
  déterministe), les interruptions des UART, de l'ADC et du SPI ; USB, MMC,
  UART et SPI n'ont pas de pair (détail : `README.fr.md` du runtime GP32 de
  m0boy). Les mesures de la campagne ci-dessus sont antérieures à cet ajout.
  Les instantanés écrits avant lui ne se rechargent pas.
- Certains titres écrivent sur la carte au démarrage. Her Knights, avec
  `--readonly` dans le runtime m0boy, reste bloqué sur son premier logo en
  relisant sans fin son archive.
- Un appel de service HLE inconnu est listé en fin de rapport.
