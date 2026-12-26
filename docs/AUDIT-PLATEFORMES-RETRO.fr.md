# Plateformes rétro : audit mesuré de la recompilation (26 décembre 2026)

Game Boy, Z80 (Master System, SG-1000), NES, PC Engine, SNES, Vectrex, Mega Drive, NEOGEO Pocket. Complète
[l'audit par lecture](AUDIT-RECOMPILATEURS.fr.md) (non répété ici) avec des mesures, et situe chaque plateforme par rapport aux
deux modèles : [machine fidèle](RECOMPILATION-MODELE-SATURN.fr.md) et [vrai portage](RECOMPILATION-PORTAGE.fr.md).
ARM, Saturn et l'ancien générateur « desktop » Game Boy sont hors sujet.

## Méthode et limites

- m0boy `375496f` (avec les améliorations 68000 du jour), construit en Release avec le compilateur choisi par le projet ;
  cibles `pc` (`meta` pour la Game Boy), hôtes sans fenêtre ; `perf stat -e instructions:u`, 600 trames.
- Programmes synthétiques assemblés pour l'occasion : boucle de 10 à 14 instructions (lecture, ALU, écriture en RAM,
  appel et retour, branchement), écran éteint, sans interruption ni accès aux périphériques.
- Coût par instruction invitée = (total − total du même hôte sur une boucle d'attente) / instructions invitées. Le nombre
  d'instructions invitées vient du compteur de l'hôte (GB, Mega Drive) ou des cycles affichés divisés par le coût de la
  boucle (calculé à la main : précision de l'ordre de 5 %, 15 % pour la SNES).
- Ces chiffres mesurent le **chemin CPU le plus favorable**. Un jeu, avec ses accès aux registres, coûtera davantage.
  La part de la vidéo et du son n'est pas représentative. Aucun matériel n'a été mesuré, aucune ROM commerciale utilisée.
- Profil de couverture : 60 trames en `--interp` puis régénération (GB, NES, PCE, SNES, Vectrex) ; SG, SMS et Mega Drive
  ont été traduits statiquement.
- Scripts hors dépôt : `br/ag8build/measure/` (`m.py`, `vec.py`, `ngp2.py`).

## Comparaison (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| SG-1000 (Z80) | 8,6 | 70 | 657 | vidéo |
| Game Boy (SM83) | 9,1 | 84 | 114 | conversion d'image de l'hôte (57 %) |
| NES (6502) | 9,1 | 69 | 795 | conversion de l'hôte et PPU ; **dérive du temps** (P1) |
| Master System (Z80) | 11 | 69 | 277 | VDP (81 %, remplissage pixel par pixel écran éteint) |
| Vectrex (6809) | 13 | 143 | 148 | |
| PC Engine (HuC6280) | 15 | 73 | 314 | aiguilleur au retour (P3) |
| Mega Drive (68000) | 23 | 273 | 669 | son (64 %), puis 68000 |
| SNES (65816) | environ 89 | environ 1000 | 4528 | SPC700/DSP (environ 60 %), accès mémoire du code traduit (P4) |
| NEOGEO Pocket (TLCS-900) | non isolé | non isolé | 2983 | `ngp_tick` et handlers d'interpréteur (P6) |
| Neo Geo | non mesuré | non mesuré | | aucune fixture ; même émetteur 68000 que la Mega Drive |

MSX et Game Gear partagent le traducteur Z80 de la SG-1000 et de la Master System (non mesurés). WonderSwan et DOS sont
interprétés.

## Constats, par priorité

Effort : P petit, M moyen, G grand. Sauf mention « mesuré », les gains sont des estimations.

### P1. NES : le code traduit fait tourner le processeur environ 10 % trop vite

- Où : `targets/nes/runtime/nes.c:241` (`cpu_until = nes->cpu.cycles + step`).
- Mesuré : sur 600 trames, 19 656 151 cycles en natif contre 18 309 973 en `--interp` ; la boucle d'attente donne
  17 920 807 dans les deux cas (la valeur attendue est d'environ 17,87 millions). Les empreintes diffèrent.
- Cause : le budget d'une ligne part du compteur courant, donc le dépassement n'est jamais repris. Le code traduit ne
  teste le budget qu'aux étiquettes (dépassement plus long), l'interpréteur après chaque instruction (environ 2,5 %).
- Faire : cumuler une échéance absolue (`line_until += step`) et la sauver dans l'état ; `pce.c:326` le fait déjà
  (`cpu_target`). Gain : temps juste, et environ 9 % d'instructions invitées exécutées en moins par trame.
- Risque : faible à moyen (empreintes et états sauvés à régénérer). Effort : P.
- Vérifier : cycles natifs égaux à ceux de `--interp` à une instruction près ; `tests/test_nes_e2e.py`.
- Les autres hôtes mesurés (SG, SMS, PCE, SNES, Vectrex) ne montrent pas cette dérive.

### P2. NES : le code non traduit coûte deux fois plus que l'interpréteur

- Où : `targets/nes/runtime/6502.c:535` à `:556` (recherche `nes_gen_lookup`, puis `nes6502_interp` pour **une** instruction).
- Mesuré : projet sans profil 133 instructions par instruction, contre 69 avec `--interp`. PC Engine sans profil : 74
  contre 73, pas de surcoût.
- Faire : dans ce cas, laisser l'interpréteur avancer jusqu'à un transfert de contrôle, et ne chercher une région qu'aux
  cibles de saut, d'appel et de retour. Gain : jusqu'à 133 → environ 75 sur le code manquant et le code en RAM.
- Risque : faible (les entrées au milieu d'un bloc doivent rester des cibles connues). Effort : P à M.
- Vérifier : même banc ; `run_hash` identique après P1.

### P3. Retour à l'aiguilleur à chaque `RTS` (confirme D1, chiffré)

- Où : `goto dyn` dans les `RTS` émis (`recompiler/src/system/{nes,pce,snes,vectrex}/emitter.cpp`, et `RTS` 68000 :
  `goto dyn_sr` dans `md_full_code.c`), boucle `targets/pce/runtime/huc6280.c:787`.
- Mesuré (PCE) : `huc6280_run` + `pce_gen_lookup` = 27 % du total, soit environ 70 instructions hôte par retour, ou 5 des
  15 par instruction invitée. Les appels directs, eux, restent dans la région (`goto`).
- Faire : à l'`RTS`, comparer l'adresse dépilée aux sites de retour connus de la région et faire un `goto` ; sinon
  aiguilleur. Même passe pour les quatre émetteurs, puis pour le 68000.
- Gain estimé : PCE 15 → 10 à 11 sur ce banc ; moins ailleurs. Risque : faible (tester l'échéance et la banque avant le
  `goto`). Effort : M. Vérifier : empreintes contre `--interp`.

### P4. SNES : chaque accès mémoire du code traduit passe par le bus complet

- Où : `targets/snes/runtime/snes_gen.h:56` à `:65` (`SNES_RD`/`SNES_WR`), `snes.c:765` (`snes_bus_read`) et `:868`
  (`snes_bus_write`, avec deux `getenv` de diagnostic sur la route de la WRAM, `:874` à `:889`).
- Mesuré : environ 89 instructions par instruction, dont environ 35 dans `snes_bus_read`/`write` (part relevée par
  échantillonnage) et 35 dans les régions elles-mêmes. Même une adresse constante (`$0010`) est appelée.
- Faire : page directe, pile et adresses constantes en WRAM écrites en ligne (`machine.wram`), avec le coût de vitesse
  constant ; `mdr` mis à jour ; sortir les diagnostics de la compilation des jeux.
- Gain estimé : 89 → 50 à 60. Risque : moyen (bus ouvert, SA-1, traces deepeel : garder le chemin lent sous ces options).
  Effort : P à M. Vérifier : `tests/test_snes_recomp.py`, `audio_hash` et `image_hash`.
- L'interpréteur SNES coûte environ 1000 instructions par instruction (`snes_interp` 36 %, bus, HDMA) : tout ce que la
  couverture ne traduit pas est très cher. À profiler séparément.

### P5. Son émulé à plein coût même quand il est muet

- Où : `targets/snes/runtime/snes_dsp.c:349` (`snes_dsp_clock`, un appel par horloge), `targets/megadrive/runtime/
  md_full_audio.c:104` (`audio_run`, échantillon par échantillon).
- Mesuré : programmes qui ne touchent jamais au son. SNES : DSP 35 à 38 % (environ 2,6 M par trame). Mega Drive : 64 %
  (environ 0,7 M par trame), alors que `md_ym2612.c:321` saute déjà les opérateurs muets.
- Faire : SNES, un traitement par échantillon (32 horloges d'un bloc) tant qu'aucun registre DSP ni l'écho n'est touché ;
  Mega Drive, émettre les silences par lots (YM mort et PSG à volume 15).
- Gain estimé : SNES 10 à 20 % du total ; Mega Drive fort en silence seulement, faible en jeu. Risque : moyen (écho,
  lectures `ENVX`/`OUTX`). Effort : M (SNES), P (Mega Drive). Vérifier : PCM identique.

### P6. NEOGEO Pocket : le temps est avancé à chaque instruction (confirme N1)

- Où : `targets/ngp/runtime/ngp.c:669` à `:694` et `:313` (`ngp_tick`), `recompiler/src/system/ngp/emitter.cpp:479`.
- Mesuré : boucle de calcul, `ngp_tick` = 21 % et `ngp_check_pending` = 5 % du total natif, soit environ 85 instructions
  hôte par instruction (27 à 30 dans l'hôte interprété, compilé autrement). Les handlers `src_ops`/`reg_ops` restent
  appelés : la traduction n'économise que le décodage (natif 2983 M, interpréteur 3356 M, hôtes différents).
- Faire : échéance unique (ligne, timers, Z80, IRQ), puis régions avec handlers spécialisés.
- Gain estimé : 30 à 60 % du cœur et du tick. Risque : moyen. Effort : P (tick), G (régions).
- Vérifier : `run_hash` natif contre `ngp_host` (identiques aujourd'hui sur ce banc), `tests/test_ngp_e2e.py`.

### P7. 68000 : reste une échéance par instruction, registres en mémoire

- Où : code émis (`recompiler/src/cpu/m68k/emitter.cpp`), `md_full_cpu.c:92` à `:100`.
- Mesuré : 23 instructions par instruction, dont environ 14 dans la région et le reste dans `md_full_step_native`,
  `run_slice` et la boucle de trame.
- Constaté dans le code émis depuis la ROM : `SR` en locale et drapeaux différés (acquis du jour), mais `fc_ +=` puis
  `if (M68K_OVER)` après **chaque** instruction, `D`/`A` lus et écrits dans `m->`. Aucune garde `memcmp` ici : le coût de
  garde cité par l'audit précédent (M1) ne concerne pas le code en ROM de la Mega Drive.
- Faire : une échéance par bloc droit (sortie précise en repli), registres en locales entre deux accès au bus.
- Gain estimé : 23 → 15 à 17 ; profite à la Mega Drive, à la Neo Geo et au son Saturn. Risque : moyen (date des IRQ).
  Effort : M à G. Vérifier : `tests/m68k_forms.py`, `tests/test_megadrive_e2e.py`, films.

### P8. Vérifications des autres pistes de l'audit précédent

- G1 (`-Os` du code Game Boy sur PC) : mesuré avec `-DGBL_GEN_OPTIMIZE_SIZE=0`, 9,06 → 8,85, soit **2 %** (et non 0 à
  20 %). Une ligne, mais plus prioritaire.
- G2 (`gbl_rd`, `gbl_wr`, pile) : mesurés à environ 2,9 instructions par instruction sur ce banc ; le gain de 3 à 6 annoncé
  est trop haut.
- Sans profil, GB, NES et PCE compilent **zéro** instruction (voulu : `recompiler/src/build.cpp:607`). `m0recomp` seul
  produit alors un projet entièrement interprété ; la GB le dit, le NES affiche seulement « 0 compiled ».
- `sg1000_host`, écran éteint, signale `out_mismatch=115200` (toutes les lignes) en natif comme en `--interp` : écart entre
  le rendu rapide et le rendu de référence, à vérifier.
- Master System écran éteint : `gg_vdp_catchup` fait 81 % du total, en boucle de remplissage 16 bits non vectorisée.
  Gain réservé aux lignes éteintes : faible en jeu.

## Gains rapides

| # | Action | Gain | Effort |
|---|---|---|---|
| 1 | NES : échéance de ligne absolue (P1) | temps juste, −9 % d'instructions invitées | P |
| 2 | SNES : `getenv` hors du bus, WRAM à adresse constante en ligne (P4) | 89 vers 60 à 70 (estimation) | P |
| 3 | NES : pas de recherche à chaque instruction non traduite (P2) | code manquant divisé par 1,7 environ | P |
| 4 | `ngp_tick` à échéance (P6) | 30 % et plus du cœur (estimation) | P |
| 5 | `RTS` vers les sites connus, PCE d'abord (P3) | PCE −25 à −30 % du CPU | M |
| 6 | Silences audio par lots en Mega Drive (P5) | scènes muettes | P |

## GPU, HLE, mutualisation

- **GPU** : aucun effet sur le coût CPU. Sur les bancs GB et NES, la première dépense est la conversion d'image de l'hôte
  (palette vers pixels) : elle peut aller dans un shader commun aux cibles PC (estimation : gain sur ces totaux seulement ;
  les firmwares gardent le logiciel). Fonds et sprites sur GPU : SNES puis Mega Drive et Neo Geo, avec le socle Saturn.
- **HLE** : BIOS Neo Geo en place. Pilotes sonores (SPC700, Z80) : hypothèse non mesurée, risque élevé ; P5 d'abord.
  DMA et copies : natifs dans le modèle portage seulement, où leur durée n'est plus observée.
- **Mutualiser** : échéance « prochain évènement » absolue (P1, P6, P7) ; aiguilleur et retour connu (P3) pour
  6502, HuC6280, 65816, 6809 et 68000 ; chemin mémoire avec WRAM en ligne (P4, G2) ; un seul `M0_DIAG` pour les
  diagnostics ; un script de mesure commun à partir de celui utilisé ici.

## Les deux modèles, plateforme par plateforme

Jugement d'après la lecture et les mesures ci-dessus ; les efforts sont des estimations. Le [modèle fidèle](RECOMPILATION-MODELE-SATURN.fr.md)
demande : régions gardées, repli interprété et relevé des manques, budget jusqu'au prochain évènement, mémoire ordinaire en
ligne, attentes sautées, mode de référence.

| Plateforme | Manque pour le modèle fidèle | Vrai portage : difficulté propre |
|---|---|---|
| GB/GBC | rien de structurel ; mémoire en ligne (faible) | forte : STAT, effets par ligne, code comptant les cycles, banques |
| SMS/GG/SG/MSX | rien de structurel | moyenne : IRQ de ligne et VBlank ; banques à résoudre à la traduction |
| NES | échéance juste (P1), repli (P2), retour (P3) | très forte : sprite 0, `$2002`, IRQ de mapper, temps par cycles |
| PC Engine | retour (P3) | forte : IRQ raster fréquentes |
| SNES | mémoire en ligne (P4), son (P5), repli très cher | forte : HDMA, IRQ H/V, SPC700 et coprocesseurs sur leurs fils |
| Vectrex | retour (P3) | très forte : l'image dépend du temps des écritures VIA ; rester fidèle |
| NGP | tout le modèle : régions, budget (P6) | moyenne, après les régions ; Z80 sonore sur son fil |
| Mega Drive | budget par bloc (P7), Z80 encore interprété | moyenne : DMA et H-int natifs possibles ; Z80 et YM sur leur fil |
| Neo Geo | budget par bloc (P7) | la plus faible du lot : peu d'effets par ligne, sprites à présenter à la trame |

Pour le portage, la même marche partout : (1) reconnaître les attentes et lister celles qui restent ; (2) option sans
comptage de cycles ; (3) registres matériels à adresse connue en appels natifs ; (4) une fonction C par fonction du jeu,
registres en locales. Les étapes 1 et 4 sont communes ; commencer par la Neo Geo ou la Mega Drive (68000 partagé), puis les
Z80. NES, Vectrex et Game Boy gardent le modèle fidèle tant qu'un jeu précis ne justifie pas le portage.

## Plan par phases

| Phase | Contenu | Critère de sortie |
|---|---|---|
| 0 | script de mesure dans le dépôt, fixtures de boucle par ISA, contrôle « cycles natifs = interpréteur » | un chiffre par cœur, reproductible |
| 1 | gains rapides 1 à 4 | NES juste, SNES sous 70, manques moins chers |
| 2 | P3 commun aux cinq émetteurs ; P6 (régions NGP) | PCE autour de 10 |
| 3 | P7 (bloc 68000), P4 complet, P5 SNES | Mega Drive autour de 16, SNES autour de 50 |
| 4 | attentes explicites et option sans cycles (portage), Neo Geo puis Mega Drive | un jeu libre ou synthétique portable et comparé au mode fidèle |

Cibles chiffrées : estimations. Arrêter une piste qui donne moins de la moitié de son gain bas et le consigner ici.
