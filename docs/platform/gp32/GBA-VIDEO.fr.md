# GBA — coût du rendu et piste Vulkan HD

Le [plan de mise en œuvre Vulkan](PLAN-GBA-VULKAN.fr.md) fixe désormais
la priorité au rendu natif exact à 1× et au coût CPU des parcours AOT.
Les mesures et estimations historiques ci-dessous précèdent ce travail.

## Mesure du 26 décembre 2026

Le PPU logiciel de m0boy compose 160 lignes de 240 pixels. Sur le Ryzen 7 PRO
6850H, le coût observé reste inférieur à 0,5 ms par trame pour ces démarrages
sans entrée. La priorité proposée pour Vulkan est donc la qualité des transformations
affines. À 60 images/s, le gain CPU maximal pour ces scènes serait inférieur à
3 % des 16,67 ms disponibles, avant le coût de préparation des commandes.

| Cartouche | PPU en ms/trame | Exécution entière en ms/trame | Part du PPU |
|---|---:|---:|---:|
| A Link to the Past & Four Swords (USA) | 0,443 | 1,83 | 24 % |
| Super Mario Advance 2 (USA, Australia) | 0,370 | 2,68 | 14 % |
| Fushigi no Boushi (Japan) | 0,460 | 1,42 | 32 % |

Médianes de trois passages de 1 200 trames (192 000 lignes chacun), CPU
interprété, BIOS HLE, sans fenêtre. Temps CPU par fil autour de chaque
`gba_draw_line`, temps CPU total de la boucle du lanceur, empreintes comprises.
L'instrumentation compte une partie du coût de lecture de l'horloge dans le PPU.
Un premier passage avec CLOCK_MONOTONIC, moins coûteux mais sensible aux
préemptions, donnait respectivement 0,296, 0,226 et 0,304 ms. Ces chiffres
décrivent ce PC et ces parcours. Ils ne mesurent ni un GPU ni une console.
Il faudra remesurer les parts avec le CPU recompilé et en jeu chargé.

Depuis deepeel, avec une cartouche externe et le dépôt frère m0boy sous Linux :

```bash
src=$PWD/tools/gba_ppu_profile.c
cd ../m0boy/targets/gba/runtime
gcc -O3 -march=native -I. gba_{boot,bus,ppu,audio,save,bios,run,code}.c \
    "$src" -Wl,--wrap=gba_draw_line -o /tmp/gba-ppu
for pass in 1 2 3; do /tmp/gba-ppu "$ROM" --frames 1200; done
```

## Options et charge estimée

Estimations d'ingénierie pour une personne connaissant le moteur, sur PC,
avec réemploi de la présentation Vulkan Saturn si son découplage le permet.
Les étapes sont cumulatives. Aucun prototype GPU mesuré à ce stade.

1. **Présentation, 2 à 4 jours.** Conserver la référence CPU et transférer
   76 800 octets par trame (4,61 Mo/s à 60 Hz en 16 bits). Échelle entière
   6× en 1440 × 960 dans une fenêtre 1080p, ou 1620 × 1080 à rapport
   3:2 avec filtre au choix. Les détails restent ceux des pixels d'origine.
2. **Composition Vulkan à 1×, 10 à 18 jours supplémentaires.** Garder
   l'ordonnancement CPU, les IRQ et DMA. Au point de rendu de chaque ligne,
   enregistrer registres, origines affines et versions des blocs VRAM, OAM
   et palette modifiés. Copier ces trois mémoires entières à chaque ligne
   coûterait 16,06 Mo/trame, soit 963 Mo/s à 60 Hz. Préparer les listes
   d'objets par ligne en conservant limites et ordre. Grouper la soumission
   par trame. Comparer les 38 400 couleurs 15 bits à la référence pour les
   modes 0 à 5, effets, fenêtres, mosaïque et modifications en HBlank.
3. **Rendu HD, 5 à 10 jours supplémentaires.** Réévaluer les coordonnées
   des fonds et objets affines au centre de chaque sous-pixel. Conserver
   le découpage par ligne pour les changements de paramètres, les fenêtres
   et la mosaïque. Garder les tuiles et textes nets. À 6×, 1,38 million
   de pixels par trame, soit 83 millions/s à 60 Hz avant surdessin.
   Un tampon RGBA8 représente 5,53 Mo. Mesurer séparément préparation CPU,
   transferts et temps GPU, en particulier le 95e centile.

Budget total indicatif de 17 à 32 jours. Le risque principal est la fidélité
des effets par ligne et de la sélection des objets. Garder le logiciel pour
les empreintes, les tests sans fenêtre et les machines sans Vulkan.
