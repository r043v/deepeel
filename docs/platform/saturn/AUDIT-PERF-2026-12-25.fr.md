# Audit des performances du rendu Saturn (25 décembre 2026)

Référence avant les nouvelles options de `PLAN-VDP-MODERNE.fr.md`. Observations de l'outil, pas des mesures de matériel.

## Conditions

NiGHTS, 6 000 premières trames du film, lecteur recompilé, fenêtre 1920 × 1080 sans limiteur, Radeon intégrée (RADV),
16 threads, écran virtuel Xvfb (`MESA_VK_WSI_DEBUG=sw` : `pump` compte une copie par X qui n'existe pas sur un vrai
écran). Script : `/run/media/m/Windows/nights/win/audit.sh`, sortie `audit.out`.

## Temps total (secondes, deux passages)

| Réglage | Avant (lecteur du 24) | Actuel, mesh éteint | Actuel, mesh allumé |
|---|---|---|---|
| ×1 | 26,9 / 26,8 | 26,8 / 26,9 | |
| ×3 | 37,9 / 39,0 | 38,5 / 40,7 | 39,3 / 30,9 |
| qualité max | 88,9 / 73,3 | 82,3 / 73,3 | 74,8 / 74,2 |

- Le mesh éteint ne coûte rien : les postes GPU sont les mêmes qu'avant.
- L'écart entre passages en ×3 vient du shader spécialisé (ci-dessous), pas du code mesuré. Les premiers passages en
  qualité max ont tourné avec une charge plus forte (`grep` étranger en cours au début).

## Temps GPU par poste (secondes, mesh éteint, second passage)

| Poste | ×1 | ×3 | max |
|---|---|---|---|
| fonds et composition VDP2 (`layers`) | 1,5 | 10,2 | 42,4 |
| dessin VDP1 natif (`draw`) | 3,4 | 4,2 | 4,2 |
| copie vers la fenêtre (`copy`) | 2,0 | 2,6 | 4,9 |
| image agrandie et intermédiaire | 0,0 | 0,4 | 4,4 |
| effacement | 0,6 | 0,7 | 0,8 |

Par trame en ×3 : émulation 1,9 ms, présentation (surtout attente du GPU) 2,8 à 3,5 ms, `pump` 0,4 ms.

## Temps processeur (`perf`, ×3, cache rempli)

| Domaine | Part |
|---|---|
| SH-2 recompilé et bus | 44 % |
| son : SCSP, DSP, 68k | 26 % |
| libc | 6 % |
| VDP1 côté CPU (chronométrage, commandes) | 6 % |
| pilote Vulkan | 6 % |
| périphériques, DMA, CD | 4 % |
| pilotage Vulkan du programme | 1 % |
| autres | 7 % |

## Ce qui ressort, par ordre de gain attendu

1. **La composition VDP2** domine dès qu'on agrandit : elle refait à chaque point de sortie la recherche complète
   (registres, carte, cellule, texel, palette). En qualité max c'est plus de la moitié du temps total. Piste : la version
   par le pipeline graphique (plan n° 12), à mesurer sur un prototype.
2. **Le shader spécialisé n'est pas gardé de façon fiable** d'un lancement à l'autre : plusieurs passages ont tout
   recompilé (`build` proche de la durée du passage, presque toutes les images en shader général). Le programme n'a pas
   de `VkPipelineCache` à lui : en écrire un sur disque. Gain observé entre un cache vide et plein en ×3 : environ 8 s
   sur 39.
3. **Le son** : un quart du processeur, dont `slot_render` 7 % et le DSP 5 %. Pistes : DSP et mixage sur un fil, ou
   vectorisation des voix.
4. **Le dessin VDP1 natif en ×1** (3,4 s sur 27) : sert à la relecture par le jeu, même quand rien n'est relu.
