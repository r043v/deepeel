# Documentation deepeel

[Plan permanent de la campagne, des workers et du rendu Vulkan](plans/DEEPEEL.fr.md)

## Rangement

- `docs/` : ce qui vaut pour toutes les plateformes.
- `docs/platform/<plateforme>/` : ce qui est propre à une plateforme. Saturn et GP32 servent de modèle.

| fichier d'une plateforme | contenu |
|---|---|
| `README.fr.md` | point d'entrée : état actuel, reprise, index |
| `MATERIEL.fr.md` | faits matériels et registres |
| `COUVERTURE.fr.md` | exploration : ce qui est découvert, commandes, limites |
| `PERFORMANCES.fr.md` | interprété, précis, portage : instructions x86 par plateforme, processeur et jeu |
| `SYNC.fr.md` | synchronisation des films : recettes, écarts, mesures |
| `HLE.fr.md` | services ou boot simulés |
| `RECOMPILATION.fr.md` | recompilation et portage natif |
| `PLAN*.fr.md`, `AUDIT*.fr.md` | travail en cours, audits datés |
| `cpu/*.md` | processeur et puces |
| `HISTORIQUE.fr.md` | un jalon daté par ligne |
| `JOURNAL.fr.md` | notes détaillées de version et de campagne |

On ne crée que les fichiers qui ont un contenu. Règles de rédaction :

- français avec accents ; code et identifiants en anglais ;
- les chiffres tirés de ROM sont des observations de l'outil, pas des mesures de matériel ;
- un document de référence décrit le présent ; le passé va dans le journal, sans le réécrire ;
- ce qui n'est pas vérifié est marqué « à vérifier » ;
- une note de version propre à une plateforme s'ajoute à son journal (et une ligne à son historique) ; les autres vont
  dans [JOURNAL.fr.md](JOURNAL.fr.md).

## Plateformes

| plateforme | point d'entrée |
|---|---|
| Game Boy, Game Boy Color | [gbc](platform/gbc/README.fr.md) |
| Sega Saturn | [saturn](platform/saturn/README.fr.md) |
| SNES | [snes](platform/snes/README.fr.md) |
| PICO-8 | [plan permanent de recompilation](platform/pico8/PLAN.fr.md), [remplacement de femto8](platform/pico8/PLAN-REMPLACEMENT-FEMTO8.fr.md), [journal](platform/pico8/JOURNAL.fr.md) |
| GP32 (et cœur ARMv4T) | [gp32](platform/gp32/README.fr.md) |
| Game Boy Advance | [plan et reprise](platform/gba/PLAN.fr.md), [gba](platform/gba/COUVERTURE.fr.md), [vidéo](platform/gba/GBA-VIDEO.fr.md) |
| Mega Drive | [md](platform/md/COUVERTURE.fr.md) |
| NES | [nes](platform/nes/COUVERTURE.fr.md) |
| PC Engine | [pce](platform/pce/COUVERTURE.fr.md) |
| Master System, Game Gear, SG-1000 | [sega8](platform/sega8/COUVERTURE.fr.md) |
| MSX | [msx](platform/msx/COUVERTURE.fr.md) |
| Neo Geo | [neogeo](platform/neogeo/COUVERTURE.fr.md) |
| Neo Geo Pocket | [ngp](platform/ngp/COUVERTURE.fr.md) |
| WonderSwan | [ws](platform/ws/COUVERTURE.fr.md) |
| Vectrex | [vectrex](platform/vectrex/RECOMPILATION.fr.md) |
| DOS | [dos](platform/dos/COUVERTURE.fr.md) |

## Documents communs

| sujet | document |
|---|---|
| norme de couverture | [COUVERTURE](COUVERTURE.fr.md), [catalogue des essais](CATALOGUE.fr.md) |
| égalisation des plateformes | [CONVENTIONS-PLATEFORMES](CONVENTIONS-PLATEFORMES.fr.md), [CONFORMITE-PLATEFORMES](CONFORMITE-PLATEFORMES.fr.md) |
| recompilation | [modèle fidèle](RECOMPILATION-MODELE-SATURN.fr.md), [vrai portage](RECOMPILATION-PORTAGE.fr.md), [audit](RECOMPILATION-AUDIT.fr.md), [interface m0boy](m0boy-consommation.fr.md), [plan Z80](platform/RECOMPILATION-Z80.fr.md), [plan 6502](platform/RECOMPILATION-6502.fr.md), [plan SM83](platform/RECOMPILATION-SM83.fr.md), [plan WonderSwan et DOS](platform/RECOMPILATION-WS-DOS.fr.md), [plan 68000](platform/RECOMPILATION-M68K.fr.md), [contexte permanent GBA/GP32](platform/RECOMPILATION-GBA-GP32.fr.md), [contexte permanent Cortex-M0+](platform/RECOMPILATION-M0PLUS.fr.md) |
| campagne | [CAMPAGNE](CAMPAGNE.fr.md), [remontée des workers](REMONTEE-WORKERS.fr.md) |
| synchronisation | [DESYNC](DESYNC.fr.md), [critère d'écran](CRITERE-ECRAN.fr.md), [domaines](DOMAINES.fr.md), [DSY4](../desync/docs/DSY4.fr.md) |
| émulateurs | [liste](EMULATEURS.fr.md), [profils](COMPATIBILITE-EMULATEURS.fr.md), [matrice](COMPATIBILITE-MATRICE.fr.md) |
| outils | [dasm](DASM.fr.md), [variables d'environnement](VARIABLES.fr.md), [Windows](WINDOWS.fr.md) |
| reste à faire, historique | [RESTES](RESTES.fr.md), [JOURNAL](JOURNAL.fr.md) |
