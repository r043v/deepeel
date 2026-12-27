# Conventions communes à toutes les plateformes

Relevé du 27 décembre 2026, fait par lecture du code de `memscan` et de `m0boy`, puis vérifié sur
fixtures synthétiques pour la PC Engine et la SNES (boucle couverture, recompilation, exécution, manques
relus, aucun manque restant). Le tableau de coût précise ses propres essais. Une case « à vérifier » est à établir avant de la corriger.

## Les conventions

### Échange entre deepeel et la recompilation

1. deepeel exporte sa couverture dans un seul format : `# deepeel <plateforme> coverage v1`.
2. `m0recomp` la lit directement avec le lecteur commun `m0boy/deepeel_cov.h` : ni convertisseur, ni format parallèle.
3. Le programme recompilé écrit ce qu'il a dû interpréter dans ce même format, relisible par `m0recomp` et deepeel.
4. Le code exécuté en RAM est rattaché à ses octets d'origine.

### Recompilation

Elle suit [le modèle fidèle](RECOMPILATION-MODELE-SATURN.fr.md), puis [le portage natif](RECOMPILATION-PORTAGE.fr.md) :

1. traduction par régions, registres en variables C, drapeaux calculés seulement s'ils sont lus ;
2. temps compté jusqu'au prochain évènement, boucles d'attente sautées ;
3. interpréteur conservé derrière une option comme oracle, mêmes empreintes d'images et d'état ;
4. un seul traducteur par processeur, partagé entre les plateformes ;
5. coût mesuré en instructions hôte par instruction invitée, consigné.

## État : la couverture deepeel

| Plateforme | Comment `m0recomp` la reçoit | À faire |
|---|---|---|
| Game Boy, GBC | lecteur commun ; manques des programmes recompilés en v1 | retour des manques à vérifier sur fixture |
| Neo Geo, Neo Geo Pocket | lecteur commun | retour des manques à vérifier |
| Master System, Game Gear, SG-1000, MSX | lecteur commun ; manques des programmes recompilés en v1 | retour des manques à vérifier sur fixtures |
| Vectrex | format commun v1 écrit par `deepeel vectrex explore`, relu directement par `m0recomp` ; manques v1 des projets recompilés | retours de sous-programme, liens entre régions ; voir [couverture](platform/vectrex/COUVERTURE.fr.md) |
| Cortex-M0+ (META, Pokitto) | format commun v1 écrit par `deepeel meta explore` et `deepeel pokitto explore`, relu directement par `m0recomp` ; manques v1 des projets recompilés | code en RAM, périphériques non modélisés ; voir [couverture](platform/m0plus/COUVERTURE.fr.md) |
| DOS | format commun v1 écrit par `deepeel dos explore-hle`, clôture statique comprise (drapeaux 4 et 20) ; relu directement par `m0recomp` ; repli statique borné pour les anciens rapports de têtes | MZ/COM réels, x87 et ports complets |
| NES | lue directement (testé) ; profil propre encore accepté ; manques en v1 | marques statiques |
| PC Engine | lue directement (testé : jetons `@adresse` et `~MPR`, boucle complète sur fixture) | retours de sous-programme, liens entre régions |
| Mega Drive | lue directement (testé : même code produit) ; manques en v1 | instructions Z80 en RAM, encore dans le profil propre |
| SNES | lue directement (testé : jetons `@adresse` et `~contexte`, boucle complète sur fixture) | retours de sous-programme, liens entre régions |
| Saturn | profils SH-2 propres, et recherche statique | rattacher au format commun, à vérifier |
| GBA, GP32 | cartes et format propres | confiées à un autre agent |
| WonderSwan | lecteur commun (testé) ; portage `--ws-port` : registres constants natifs, DMA et appels C directs | retour des manques au format commun ; étape 5 sans objet (un seul V30MZ) |

La couverture v1 donne la position dans la ROM, pas l’adresse vue par le processeur. Elle se déduit sur les
cartouches à fenêtres fixes (NES NROM et UxROM). Sur les machines Sega et MSX, dont le mapper est libre, deepeel
ajoute depuis la 0.615.0, en fin de ligne, des jetons `@<adresse CPU hexadécimale>`.

Jetons facultatifs d’une ligne de couverture, après les champs existants, répétables, ignorés des anciens
lecteurs : `@<adresse>` (adresse vue par le processeur) et `~<contexte>` (banque, MPR, drapeaux). La PC Engine
et la SNES les écrivent : `~` porte les huit octets MPR (16 chiffres hexadécimaux) sur PC Engine et
K/DBR/D/M-X-E (10 chiffres) sur SNES. Les manques des programmes recompilés et le fichier `<nom>.ctx.cov`
écrit par deepeel via `M0_COVERAGE` sortent aussi en v1, avec ces jetons. Le build ne repasse plus la carte
PNG en `--coverage-map` : les jetons `@` de la couverture nomment déjà les fenêtres CPU.

Toutes les lectures prennent les marques seulement statiques (drapeaux 4 et 20), comme la compilation Game Boy ;
une donnée prouvée n’est jamais compilée.

Extensions de la v1 pour ce que la position dans la ROM ne dit pas, en fin de ligne et ignorées des anciens
lecteurs : `@adresse` (vue par le processeur) et `~contexte` (banque, MPR ou drapeaux), en hexadécimal.

## État : la recompilation

| Plateforme | État | Manque principal |
|---|---|---|
| Saturn | régions, portage natif commencé | portage |
| Game Boy, NES, PC Engine, SNES | régions | retours de sous-programme, liens entre régions |
| Vectrex | régions 6809, couverture v1, observateurs et registre VIA dans deepeel | retours de sous-programme, liens entre régions |
| Master System, Game Gear, SG-1000, MSX | traducteur Z80 commun | liens avec les autres Z80 |
| Mega Drive | 68000 par régions, Z80 son par le traducteur commun | portage |
| Neo Geo | 68000 par régions, Z80 à part | traducteur Z80 commun |
| Neo Geo Pocket | une fonction par instruction, Z80 interprété | vraie traduction TLCS-900 |
| WonderSwan | régions V30MZ, portage commencé (`--ws-port`), 20,3 instructions hôte par pas invité sur la fixture (259 avant ; mesure de son auteur) | portage |
| Cortex-M0+ (META, Pokitto) | chaînes Thumb-1 par pages (META), entrées C (Pokitto), couverture v1, observateurs et registres des cartes | code en RAM, interruptions et périphériques non modélisés, portage natif |
| DOS | régions x86 plates, repli interpréteur, attentes sautées, couverture v1 par deepeel (LE) | MZ/COM réels, x87 et ports complets, relogements MZ |
| GBA, GP32 | confiées à un autre agent | |

## État : coût mesuré sur fixtures synthétiques

Instructions hôte par instruction invitée, hors boucle d’attente. Relevé du 27 décembre 2026 avec
`perf stat -e instructions:u` sur cette machine : observations d’outil, pas mesures matérielles. Les fixtures
sont synthétiques, sans jeu ; ces chiffres ne se comparent pas aux lignes de jeux de
[PERFORMANCES-PLATEFORMES](PERFORMANCES-PLATEFORMES.fr.md).

| Plateforme | Code traduit | Interpréteur du même projet | Méthode et fixture |
|---|---:|---:|---|
| DOS | 86,3 | 354,0 | hôte généré ; LE de 6 000 050 pas invités (boucle de calcul sans attente), couverture produite par `deepeel dos explore-hle` |
| Vectrex | 11,1 | 145,1 | 600 trames ; boucle de 11 instructions / 47 cycles (RAM, appel, retour), 4,21 M instructions invitées comptées par les cycles ; coût de la boucle d’attente IFR retranché |
| Cortex-M0+ META | 6,6 (7,5 brut) | 210,7 | 30 trames ; boucle de 9 instructions / 12 cycles, 18,08 M instructions invitées comptées par les cycles ; attente d’événement retranchée |
| Cortex-M0+ Pokitto | 87,4 | 103,6 | harnais `m0_board_test` de gm0 ; même boucle, 30 trames, 18,08 M instructions invitées ; sans attente |

## Ordre

1. Lecture directe de la couverture partout : peu coûteux, et toute la suite en profite.
2. Retour des manques dans le même format.
3. Recompilation des plateformes en retard : Neo Geo Pocket, DOS, Z80 de la Neo Geo.
4. Portage natif.

## Restes Saturn sortis de l'objectif en cours

Workers de couverture sous 10 images par seconde (environ 7,5 à 8,5 sur WipEout), textures sur GPU, chargement de
packs, anticrénelage, et les points 10 à 12 de [PLAN-VDP-MODERNE](platform/saturn/PLAN-VDP-MODERNE.fr.md).
