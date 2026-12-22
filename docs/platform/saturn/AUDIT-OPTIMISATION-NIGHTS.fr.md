# NiGHTS — audit Linux et plan d’optimisation du 22 décembre 2026

## Décision

Traiter en premier la régulation des trames et les attentes SH‑2. Pour augmenter
le débit du C généré en jeu, rendre les blocs compatibles avec un esclave actif
avant d’en émettre davantage. Reporter le portage GPU supplémentaire et la
recompilation complète du 68000 jusqu’à une nouvelle mesure après ces travaux.

## Protocole

- Lecteur Linux LTO + PGO, runtime m0boy a4633da, SHA‑256
  `2d1992253435632a772dc4da37908c8df1eb2d5b240563b23bd6392393f64c11`.
  Ryzen 7 PRO 6850H, Vulkan sous Xvfb, SDL audio dummy. Le mixage et la mise
  en file sont sollicités, le serveur audio et le compositeur du bureau restent
  hors mesure. Le processus cadencé utilise amdgpu (compteur DRM gfx actif).
- Dans `output/nights/native-20261221/audit-jeu/`, scripts locaux
  `bash run bios`, `bash run hle`, `bash paced biospace`,
  `bash unpaced biosmute --mute`. Un processus à la fois, chacun sur 3 300
  trames. Entrée synthétique de fenêtre, Start pendant 5 trames sur 90,
  masque libretro 8 sur deux octets little-endian, zéro sinon.
  Le film de couverture reste indépendant de ce test.
- `DEEPEEL_SAT_VAUDIT=1`, `perf record -e cycles:u -F 199`.
  Un intercepteur local date SDL_GetKeyboardState avec CLOCK_MONOTONIC
  une fois par trame. `python3 stats.py bios hle biospace biosmute` isole
  les 598 intervalles entre les relevés 2701 et 3299, hors captures GPU
  et log des captures aux trames 2700 et 3300. Les deux modes n’atteignent
  pas les mêmes positions au même numéro de trame. Comparer les variantes
  à entrées et mode identiques. Une passe par configuration, chiffres
  indicatifs sur cet hôte.

## Mesures dans Spring Valley

Les captures Vulkan de 2700 et 3300 montrent la partie dans les deux modes.
Le budget NTSC est de 16,72 ms à 59,82 Hz. Le débit brut correspond au
nombre de trames divisé par la durée totale, sans moyenne de fréquences.

| Mode | ms/trame | Médiane ms | p95 ms | Trames/s | Au-delà du budget |
|---|---:|---:|---:|---:|---:|
| BIOS libre | 13,92 | 10,77 | 26,21 | 71,82 | 23,4 % |
| HLE libre | 15,24 | 11,73 | 28,78 | 65,61 | 23,4 % |
| BIOS libre muet | 13,78 | 10,61 | 25,51 | 72,56 | 23,4 % |
| BIOS cadencé | 18,51 | 16,73 | 31,84 | 54,02 | — |

Sous BIOS cadencé, 90,3 % de la cible. Les captures GPU de 2700 et 3300
sont identiques octet pour octet au mode libre. La temporisation volontaire
rend le taux de dépassements peu informatif en mode cadencé. Le témoignage
de 75 % sur le bureau reste à reproduire avec le son réel, la même scène
et le même environnement graphique.

En muet, l’écart de débit brut est proche de 1 % sur une passe.
Les captures BIOS restent identiques. saturn_snd_tick représente encore
9,1 % des cycles utilisateur.

### Où vont les cycles utilisateur en jeu ?

| Symbole, coût propre après LTO | BIOS | HLE |
|---|---:|---:|
| blk_run | 27,6 % | 26,3 % |
| wait_loop | 11,2 % | 10,8 % |
| slave_catch_up_run | 10,1 % | 9,5 % |
| saturn_snd_tick | 8,9 % | 8,5 % |
| step_inner | 6,8 % | 7,8 % |
| chain | 6,1 % | 6,4 % |
| saturn_vdp1_walk | 4,4 % | 4,7 % |
| native_sequential | 4,0 % | 4,7 % |
| sat68k_md_full_execute | 1,2 % | 1,0 % |

Les fonctions intégrées par le compilateur sont attribuées à leur appelant.
Ces parts d’échantillons indiquent les zones à étudier, sans prédire les gains.

Sur les 3 300 trames, démarrage inclus, le temps moyen dans present est
de 0,19 ms sous BIOS et 0,26 ms en HLE. Les attentes Vulkan cumulées
représentent 0,27 et 0,31 ms/trame, susceptibles de recouvrir d’autres
mesures. Le compteur Vulkan frames reste à zéro dans ce chemin, utiliser
le dénominateur de la fenêtre. Une partie du travail VDP1 a lieu pendant
saturn_run. Une mesure GPU horodatée reste nécessaire avant tout déplacement
du parcours des commandes.

## Plan par ordre de priorité

### 1. Réguler les trames longues et mesurer leur cause

Dans `targets/saturn/host/saturn_window.c`, un dépassement remet l’échéance
à l’heure courante. Une trame courte qui suit perd alors son avance.
Sur les intervalles libres, simuler un rattrapage plafonné à une période
donne 53,88 → 58,43 trames/s sous BIOS et 51,49 → 55,55 en HLE
(`python3 cadence.py bios hle`). Modèle idéal à coût constant, sans
granularité de SDL_Delay. Le p95 sur deux trames atteint 37,45 et 40,44 ms
pour 33,43 disponibles. La régulation seule ne suffira pas.

- Ajouter un relevé facultatif par trame avant/après saturn_run, présentation,
  attente, taille de file audio et échanges de tampons VDP1. Distinguer les
  trames émulées des images effectivement renouvelées. Garder les métriques
  désactivées en production.
- Essayer une échéance absolue avec un retard récupérable d’une trame,
  réinitialisée après pause ou perte de focus. Aucun saut d’instruction,
  d’entrée ou de trame. Conserver si le débit cadencé monte sans hausse des
  coupures audio ni de la latence des commandes. Vérifier sur le bureau réel.

### 2. Éviter de redécoder les mêmes attentes

`targets/saturn/runtime/sh2.c`, fonctions wait_loop, idle, slave_waits.
Le détecteur cherche la branche, copie les registres et simule jusqu’à deux
passages. Compter les appels, refus par motif et tours évités par PC et CPU.
Tester un cache de la structure décodée et des refus purement syntaxiques.
Invalider à toute écriture sur les pages de code, y compris via alias, DMA,
chargement d’état ou second SH‑2. Relire registres, T, données et horloges
à chaque décision. Ne jamais mémoriser un verdict dépendant des données.
Cible expérimentale de 5 % de cycles utilisateur en moins à état identique.

### 3. Rendre la recompilation utile avec les deux SH‑2 actifs

Dans blk_run, block_sample exige defer. trace_ready le réclame aussi.
blk_defer_slave le refuse si l’esclave tourne. Le démarrage HLE réparé
rend cette restriction particulièrement importante. Sur les 24 220 lignes
de final/coverage/hot.blocks, le seuil de recompiler/src/saturn_blocks.h
(maximum divisé par 16, plancher de 10 000) vaut 499 994. Cinq lignes passent,
deux cas C sont émis dans saturn_blocks.inc. Les fréquences fusionnées
ne donnent pas le taux d’utilisation réel de ces cas.

1. Échantillonner les entrées de blocs même sans defer, séparément par CPU,
   en distinguant chargement et partie. Compter instructions éligibles,
   exécutées en C et motifs de sortie. Mesurer la perturbation du profilage.
2. Commencer par une boucle esclave FTCSR reconnue, sans écriture partagée.
   Calculer le prochain instant observable, arrêter avant IRQ, capture FRT,
   DMA, accès partagé ou échéance du périphérique. Conserver l’ordre du bus,
   le créneau de délai, les attentes cache et le compteur de pas. Revenir
   au pas normal dès qu’une borne est incertaine.
3. Générer du C direct pour les suites registre-registre admises dans cette
   fenêtre. Classer par instructions dynamiques évitées et taille produite.
   Comparer 8, 32 et 64 séquences avec LTO + PGO et vérifier les défauts de
   cache d’instructions. Étendre ensuite aux chargements WRAM prouvés sûrs.
   Refuser une simple suppression de la garde defer.

### 4. Son, périphériques et vidéo

- Décomposer saturn_snd_tick entre 68k, DSP, voix, timers et transferts.
  Le mode muet conserve la simulation sonore. Mesurer les échéances déjà
  calculées avant de regrouper les ticks jusqu’au prochain échantillon,
  timer, IRQ ou accès visible à la RAM sonore. Comparer aussi les PCM.
  Réexaminer le 68k natif complet si son exécution devient dominante.
- Mesurer la longueur des listes VDP1 et les attentes GPU sur les seules
  trames longues. Si le coût vient du parcours CPU, tester le décodage
  incrémental invalidé à l’écriture. Conserver sur CPU le moment observable
  de fin de dessin et les interruptions. Ne déléguer davantage au GPU
  qu’après mesure des synchronisations et comparaison des images.

## Validation et décision de livraison

- Faire trois séries alternées référence/variante, avec le même compilateur,
  le même entraînement PGO, la même scène et le même mode de son. Ajouter
  au profil PGO une séquence de jeu, le préfixe BIOS de 1 500 trames couvre
  surtout le démarrage. Mesurer cycles et instructions hôte par pas maître,
  instructions des deux SH‑2, débit, p95 et p99. Suivre séparément le coût
  des observateurs de couverture.
- Critères proposés pour la partie NTSC sur l’hôte cible, au moins 59
  trames/s en cadence et p95 sur deux trames libres sous 33,43 ms, sans
  sous-alimentation audio. Contrôler aussi les images et la réponse du jeu.
- Pour chaque changement d’exécution, cinq tests Saturn, cas limites
  IRQ/DMA/cache, états binaires à plusieurs points en BIOS et HLE face
  à leur propre référence corrigée, comparaisons des captures et du son.
  Rejouer ensuite le TAS complet résolu via TASVideos, contrôler la
  couverture et conserver séparément profils, sources et exécutables.
  Si l’état diverge, isoler la première instruction différente avant
  d’attribuer un gain à la variante.
