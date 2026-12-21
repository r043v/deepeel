# Game Boy / Game Boy Color — état de la plateforme

Point d'entrée de la famille Game Boy (DMG, MGB, CGB, mode GB de l'AGB) dans
deepeel. Ce fichier donne **l'état actuel de tout**, **le contexte de reprise**
du chantier en cours et les **règles générales**. Les détails sont dans
[MATERIEL.fr.md](MATERIEL.fr.md) (machine, boot ROM, passation),
[HLE.fr.md](HLE.fr.md) (boot ROM simulé en haut niveau : conception, plan),
[SYNC.fr.md](SYNC.fr.md) (profils de synchronisation des films) et
[cpu/SM83.md](cpu/SM83.md) (processeur et ISA du noyau).

Les nombres sont des **observations de l'outil** (machine m0boy concrète,
RAM à zéro, registres événementiels statiques), pas des mesures du matériel.
Les timings de boot sont des observations de nos boot ROM dans **notre**
machine : c'est la référence que le HLE doit reproduire, pas la console.

## Lancer

```
deepeel ROM.gb|ROM.gbc [options]          exploration (commande générique)
deepeel explore ROM --tas FILM.bk2        rejeu d'un film
deepeel desync run --rom R --movie F --bios cgb.bin --core m0boy --core source
deepeel desync gb-boot ROM [--bios F] [--bios-b F] [--dmg-mode]   boot réel / HLE
deepeel regs gb
```

## État actuel (14 décembre 2026)

| domaine | état | détail |
|---|---|---|
| machine GB/GBC | runtime m0boy `targets/meta/runtime/gbl_*`, 18 variantes MBC×RAM × 18 instances | [MATERIEL.fr.md](MATERIEL.fr.md) |
| CGB (VBK, SVBK, HDMA, palettes, KEY1) | émulés (`DP_GBL_CGB=1`, défaut) | |
| boot ROM CGB au rejeu | **exige le fichier de 2 304 octets** (SHA-1 vérifié contre `GBC_Firmware_World` du BK2) | `src/explore/tas.c` |
| **comparateur boot réel / HLE** | `deepeel desync gb-boot` : passation et verrouillage comparés domaine par domaine | `src/core/desync_gbboot.c` |
| boot ROM DMG | jamais exécutée : le rejeu démarre à `$0100` (trames de boot retirées du film) | |
| **HLE du boot ROM** | `gbl_boot_hle.[ch]` dans la runtime m0boy, lié à `gb-boot` ; **DMG Rev 1 identique au boot réel sur tous les domaines nommés** (10 octets de `state` restent) ; MGB, DMG Rev 0, CGB, AGB à faire | [HLE.fr.md](HLE.fr.md) §État du HLE DMG |
| table de cycles GB | **matérielle** depuis m0boy 0.10.76 (les 10 écarts de la table VBA sont le réglage de rejeu `gbl_sync_vba_cycles`) | [SYNC.fr.md](SYNC.fr.md) |
| HLE des autres plateformes | Neo Geo, GP32, DOS : **états de boot figés** (`*_bios_boot.h`) ; Saturn : services et zone de travail générés (`saturn_hle_*`, voir `platform/saturn/HLE.md`) | contraire à l'objectif demandé ici pour les états figés |
| docs `docs/GB.fr.md` | historique daté, en partie périmé (voir « fraîcheur ») | |

## Contexte de reprise — chantier « HLE GBC »

Demande du propriétaire (14/12) :

1. un HLE pour la GBC ; **tous les boot ROM et leurs variations** ;
2. **détection automatique** de la variante d'après la ROM ou le TAS ;
3. un répertoire `docs/platform/gbc/` calqué sur `saturn/`, alimenté par ce
   qui est frais, valable et certain dans les `.md` GB de `docs/` ; ces
   fichiers sont **maintenus** et servent de **contexte de reprise direct** ;
4. **tout le boot ROM fonctionnel en HLE, pas d'état gelé** : le fichier
   boot ROM ne doit **plus** être nécessaire ;
5. le HLE doit **shunter un maximum vers le natif** de la plateforme cible ;
6. `deepeel desync` est l'outil de réversing : **ce qui est inversé à la main
   doit ensuite être trouvable par desync lui-même** ;
7. pas de Python hors outils temporaires de développement ;
8. ce qui, en GB/GBC, ne suit pas l'architecture mainline de deepeel et
   m0boy est à y porter ;
9. un commit à chaque avancée probante.

### Avancement

| étape | état |
|---|---|
| relever les boot ROM réels (traces dans la machine m0boy) | fait, 12 traces, voir [HLE.fr.md](HLE.fr.md) §Oracles |
| vérifier les relevés contre une source indépendante | fait : les registres de passation sont ceux de Pandocs, à l'octet près |
| écrire le plan et les faits (ce répertoire) | fait |
| `deepeel desync gb-boot` (comparateur boot réel / HLE) | **fait (14/12)** |
| squelette du HLE dans la runtime + pont deepeel | fait (14/12) |
| HLE natif : DMG Rev 1 | **fait à 10 octets de `state` près** ; trace d'instructions identique sur tout le boot ([HLE.fr.md](HLE.fr.md) §État du HLE DMG) |
| HLE natif : MGB / DMG Rev 0 | à faire |
| HLE natif : CGB rev 0 et rev 1, mode CGB et mode DMG | à faire |
| HLE natif : AGB (mode GB de la Game Boy Advance) | à faire |
| détection automatique (en-tête ROM, BK2) | à faire |
| branchement TAS, exploration, CLI ; boot ROM plus nécessaire | à faire |
| portage vers l'architecture mainline | à faire (inventaire dans [HLE.fr.md](HLE.fr.md) §Architecture) |

Décisions du propriétaire (14/12) : le HLE tourne aussi dans les firmwares
m0boy ; les tables de palette se **recalculent**, sinon restent en dur
**par plateforme** — chaque plateforme décide de son HLE.

Les outils de tracage utilisés pour le relevé étaient temporaires (hors
dépôt, `/tmp/gbboot-oracle`). Leur successeur définitif est
`deepeel desync gb-boot` ([HLE.fr.md](HLE.fr.md) §Protocole d'oracle), qui
reprend le même protocole ; les nombres du relevé y sont reproduits à
l'identique. Tant que le HLE n'est pas lié, le côté B est une seconde image
de boot ROM (`--bios-b`) : différentiel de deux boot ROM réels, ou
déterminisme d'un boot contre lui-même.

### Conventions de travail observées pendant le chantier

- Deux sessions travaillent en parallèle dans ce dépôt et dans `../m0boy` :
  ne **jamais** faire `git add -A` ; n'ajouter que ses propres fichiers.
- Les boot ROM sont des **oracles de développement uniquement**. Aucun octet
  de boot ROM, aucun logo, aucun dump d'état dans le dépôt.
- Un nombre mesuré ici est répété comme « observation de l'outil », jamais
  comme mesure de console.

## Règles générales

1. **Aucune ROM dans le dépôt** ; fixtures générées à la construction.
2. **Les nombres sur ROM réelle sont des observations**, pas des mesures.
3. **Clés ROM compactes** : `bank * 0x4000 + (addr & 0x3FFF)`, jamais
   `bank << 16`.
4. **Un patch ancien est possiblement faux** : le réexaminer avec les
   oracles (SameBoy, Gambatte, VBA-rr, doc matérielle) avant de l'empiler.
   La fidélité matérielle remonte dans m0boy ; ce qui est propre à
   l'émulateur qui a enregistré un film va dans `cmake/m0boy-tas-compat.patch`.
5. **Le noyau d'exploration est le seul moteur** ; ses contrats sont épinglés
   par `test_core`, `test_coverage`, les fixtures.
6. **Langue** : code et identifiants en anglais, commentaires en anglais,
   docs en français.
7. **Version** : tout changement visible incrémente `CMakeLists.txt` et/ou
   est noté dans `docs/GB-HISTORIQUE.fr.md`.
8. **Métadonnées TAS** : l'API TASVideos est la source unique
   (`deepeel tasdb emu ROM TRAMES`) ; jamais l'en-tête du film.
9. **Commits** : auteur = session git (r043v) ; l'agent signe
   `Co-Authored-By: GLM <noreply@z.ai>`.

## Fraîcheur des documents GB existants

| document | jugement |
|---|---|
| `docs/GB.fr.md` §Registre matériel, §Machine embarquée, §Modélisation | valable, repris dans [MATERIEL.fr.md](MATERIEL.fr.md) |
| `docs/GB.fr.md` §Limites (« CGB en cours de validation », « runtime DMG ») et `COUVERTURE.fr.md` §3.1 (« CGB non émulés », « boot ROM absente ») | **périmé** : le runtime est CGB (`DP_GBL_CGB=1`) et le boot ROM CGB s'exécute au rejeu |
| `docs/GB.fr.md` §Rejeu TAS (0.24, 0.25), `GB-VBARR.fr.md` | valable, repris dans [SYNC.fr.md](SYNC.fr.md) |
| `docs/GB.fr.md` §BK2 CGB Gambatte | valable tant que le HLE n'existe pas |
| `docs/GB-HISTORIQUE.fr.md` | journal daté : ne pas y corriger le passé, y ajouter |

## Index

| fichier | contenu |
|---|---|
| [MATERIEL.fr.md](MATERIEL.fr.md) | machine, registres, boot ROM, état à la passation |
| [HLE.fr.md](HLE.fr.md) | boot ROM simulé : oracles, phases relevées, conception, plan, architecture |
| [SYNC.fr.md](SYNC.fr.md) | profils de synchronisation des films GB/GBC |
| [cpu/SM83.md](cpu/SM83.md) | processeur, ISA du noyau, outils de lecture du code |
| `docs/GB.fr.md` | étude générale de la plateforme (historique) |
| `docs/GB-HISTORIQUE.fr.md` | journal daté |
