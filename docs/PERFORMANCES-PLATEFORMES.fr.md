# Performances et rendu, plateforme par plateforme

Relevé du 27 décembre 2026. Les chiffres sont des observations des outils, repris des audits et de
`m0boy/docs/PERFORMANCES.fr.md` : jeux, durées et harnais diffèrent, **les lignes ne se comparent pas entre elles**.
« — » veut dire non mesuré.

## Coût par trame et par instruction d'origine

M/trame : millions d'instructions hôte par trame émulée, tout compris (processeur, image, son).

| Plateforme | Instructions hôte par instruction d'origine (code traduit) | M/trame sur un jeu | Poste dominant connu |
|---|---:|---:|---|
| Game Boy | 9,1 | 0,42 | conversion d'image de l'hôte (57 % sur banc) |
| Game Boy Color (Zelda DX) | — | — (31,0 G sur 402 reprises, trames non consignées) | rendu |
| NES | 9,1 | 1,7 | conversion de l'hôte et PPU |
| Master System, Game Gear | 11 | — (0,46 sur banc) | VDP (81 % sur banc) |
| MSX (Aleste) | — | 1,85 | — |
| PC Engine | — | — | — |
| Vectrex (Gravitrex) | — | 0,89 | rémanence |
| Mega Drive (Sonic 3) | 23 | 2,8 | son (64 % sur banc), puis 68000 |
| Neo Geo (Metal Slug) | 16,7 (68000, dans la région) | 2,8 | — |
| Neo Geo Pocket | — (refonte en cours) | 3,8 | — |
| SNES | environ 50 (89 avant le 27/12) | 6,4 (avant le 27/12) | SPC700 et DSP (environ 60 % sur banc) |
| WonderSwan (Rockman & Forte) | 41 (calcul sans attente) | 5,5 | affichage (environ 90 %) |
| Saturn | — | — | SH-2 environ 62 %, vidéo 13 %, périphériques 5 % (sous `watch`) |
| GBA, GP32, DOS, Cortex-M0+ | — | — | — |

Ce qui manque : une ventilation **par poste** (processeur, vidéo, son, périphériques, synchronisation, conversion de
l'hôte) faite de la même façon partout, sur un jeu réel et hors boucle d'attente.

## Partie graphique en Vulkan : estimation

Estimation d'après la nature du matériel, non essayée hors Saturn (et WonderSwan/GB : non). Elle vaut pour les
cibles PC ; les cibles embarquées (AKA, META) n'ont pas Vulkan.

| Plateformes | Faisabilité | Ce que le GPU ferait | Points durs |
|---|---|---|---|
| Vectrex | entière | tracer les vecteurs et la rémanence | aucun notable |
| Game Boy, GBC, NES, SG-1000, Master System, Game Gear, MSX, PC Engine, WonderSwan, Neo Geo Pocket | entière | composer tuiles et sprites à partir de la VRAM et des registres relevés à chaque ligne | changements en cours de ligne ; collisions et « sprite 0 » lues par le processeur, à calculer à part ; limites de sprites par ligne à reproduire |
| Mega Drive, SNES, Neo Geo | entière, plus de travail | idem, plus priorités, ombres et lumières, mode 7, mathématique des couleurs, zoom | effets par ligne ou par colonne nombreux |
| GBA | entière pour les modes à tuiles | tuiles, plans affines, mélanges | modes bitmap : le processeur dessine, le GPU ne fait que présenter |
| Saturn | en grande partie faite | VDP1 et VDP2 | relecture du tampon VDP1 par le processeur |
| GP32, DOS, Cortex-M0+, PICO-8 | présentation seule | conversion de palette, mise à l'échelle, filtres | pas de puce graphique : l'image est dessinée par le programme, son coût reste sur le processeur |

Autrement dit : toutes peuvent **présenter** en Vulkan ; toutes celles qui ont une puce graphique peuvent aussi y
**rendre**, avec une infrastructure commune (état par ligne et copie de VRAM envoyés à des shaders). Le gain est
fort là où l'affichage domine (WonderSwan, Master System), faible là où le son domine (SNES, Mega Drive).
