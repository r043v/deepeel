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
| Game Boy, GBC | lecture directe de la v1 par l'émetteur (`deepeel_cov.h`), hôte `--coverage` en v1, ancien format refusé ; boucle complète sur fixture | retours de sous-programme, liens entre régions |
| Neo Geo | lecture directe de la v1 (fichiers répétables) ; manques 68000 et Z80 son en v1 ; boucle complète sur fixture | traducteur Z80 commun |
| Neo Geo Pocket | lecture directe de la v1 ; manques des deux CPU en v1, Z80 de la RAM dans `~` ; boucle complète sur fixture | vraie traduction TLCS-900 |
| Master System, Game Gear, SG-1000, MSX | lecture directe de la v1, anciens `# m0boy.*.coverage.v[12]` refusés ; hôtes `--coverage` en v1 ; boucle complète sur fixtures | liens avec les autres Z80 |
| Vectrex | format commun v1 écrit par `deepeel vectrex explore`, relu directement par `m0recomp` ; manques v1 des projets recompilés | retours de sous-programme, liens entre régions ; voir [couverture](platform/vectrex/COUVERTURE.fr.md) |
| Cortex-M0+ (META, Pokitto) | format commun v1 écrit par `deepeel meta explore` et `deepeel pokitto explore`, relu directement par `m0recomp` ; manques v1 des projets recompilés | code en RAM, périphériques non modélisés ; voir [couverture](platform/m0plus/COUVERTURE.fr.md) |
| NES | lecture directe de la v1 seule, ancien profil `adresse[:banque] compteur [d]` refusé ; hôte `--coverage` en v1 ; boucle complète sur fixture | retours de sous-programme, liens entre régions |
| PC Engine | lue directement (testé : jetons `@adresse` et `~MPR`, boucle complète sur fixture) | retours de sous-programme, liens entre régions |
| Mega Drive | lecture directe de la v1 seule ; manques 68000 et Z80 de la RAM (octets dans `~`, bit 63) en v1 ; ancien profil `z80` refusé ; boucle complète sur fixture | portage |
| SNES | lue directement (testé : jetons `@adresse` et `~contexte`, boucle complète sur fixture) | retours de sous-programme, liens entre régions |
| Saturn | profils SH-2 rattachés à la v1 commune (`@PC` et seize octets dans deux jetons `~`, entrées, lignes son et programmes DSP balisés) ; `saturn-code-v1`, `deepeel-saturn-sh2-v1` et `saturn-blocks-v1` refusés ; sans profil, la recherche statique historique du disque subsiste dans le générateur | déplacer cette recherche statique sans profil dans deepeel |
| GBA, GP32 | cartes et format propres | confiées à un autre agent |
| WonderSwan | lecture directe de la v1 ; manques des instructions interprétées en v1 ; boucle complète sur fixture | portage |
| DOS | format commun v1 écrit par `deepeel dos explore-hle`, clôture statique comprise (drapeaux 4 et 20) ; relu directement par `m0recomp` ; repli statique borné pour les anciens rapports de têtes | MZ/COM réels, x87 et ports complets |

La couverture v1 donne la position dans la ROM, pas l’adresse vue par le processeur. Elle se déduit sur les
cartouches à fenêtres fixes (NES NROM et UxROM). Sur les machines Sega et MSX, dont le mapper est libre, deepeel
ajoute depuis la 0.615.0, en fin de ligne, des jetons `@<adresse CPU hexadécimale>`.

Jetons facultatifs d’une ligne de couverture, après les champs existants, répétables, ignorés des anciens
lecteurs : `@<adresse>` (adresse vue par le processeur) et `~<contexte>` (banque, MPR, drapeaux). La PC Engine
et la SNES les écrivent : `~` porte les huit octets MPR (16 chiffres hexadécimaux) sur PC Engine et
K/DBR/D/M-X-E (10 chiffres) sur SNES. Les manques des programmes recompilés et le fichier `<nom>.ctx.cov`
écrit par deepeel via `M0_COVERAGE` sortent aussi en v1, avec ces jetons. Une instruction Z80 exécutée en RAM
(Mega Drive, Neo Geo, Neo Geo Pocket) porte son adresse dans `@` et ses octets dans un `~` dont le bit 63 est
réglé (longueur aux bits 32–34, octet k aux bits 8k…8k+7). Saturn met le PC logique dans `@` et les seize
octets de l’instruction dans deux `~` (huit octets chacun, gros-boutistes) ; les lignes d’entrée, de son 68000
et de programme DSP sont balisées dans les drapeaux. Le build ne repasse plus la carte PNG en
`--coverage-map` : les jetons `@` de la couverture nomment déjà les fenêtres CPU.

Toutes les lectures prennent les marques seulement statiques (drapeaux 4 et 20), comme la compilation Game Boy ;
une donnée prouvée n’est jamais compilée. L’analyse statique reste dans deepeel : les générateurs ne font que
lire la v1 (avec le repli Saturn sans profil encore signalé ci-dessus).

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
