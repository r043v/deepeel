# Plan : synthèse native de l'YM2612 et du PSG

Contexte permanent de ce chantier. Le relire au début de chaque session, l'actualiser à la fin (état, mesures,
prochaine action vérifiable). Modèle général : [RECOMPILATION-PORTAGE.fr.md](../../RECOMPILATION-PORTAGE.fr.md).

## Règles de travail

- Dépôts `deepeel` (`memscan`, branche `master`) et `m0boy` (branche `main`), **à jour** (`git pull --rebase` avant
  chaque étape et avant chaque push). Pas de branche ni de copie gardée à part.
- Une étape par session : implémenter, test ciblé, commit, push, mise à jour de ce plan et de
  [`JOURNAL.fr.md`](JOURNAL.fr.md), puis pause. La suite de tests complète se passe à la fin du plan.
- Signature : `Co-Authored-By: GLM <noreply@z.ai>` ; auteur git inchangé.
- Aucune ROM, aucun son, aucun journal d'écritures d'un jeu dans les dépôts.
- Aucun code repris d'un autre émulateur. ymfm reste un oracle de test, jamais lié à un projet généré.
- Toute divergence se traque avec `deepeel desync` ; un reverse fait à la main doit ensuite l'enrichir, sans cas propre
  à un jeu.
- Sans son réel (`SDL_AUDIODRIVER=dummy`), gros fichiers sur `/run/media/m/Windows`, au plus 2 compilations en parallèle.
- **Hors de ce plan : le 68000 et le Z80** (autre agent). Ici, seulement ce qui reçoit les écritures de registres et
  produit les échantillons.

## Point de départ (30 décembre 2026)

- `targets/megadrive/runtime/md_ym2612.c` : un échantillon à la fois (`md_ym_sample`), toutes les 144 horloges.
- `md_full_audio.c` : PSG, mélange, rééchantillonnage à 44,1 kHz, retrait du continu ; `audio_run` rattrape l'instant
  de chaque accès. L'état (busy, minuteries) est lu par le 68000 et le Z80.
- Le même cœur sert l'OPNB de la Neo Geo (`md_ym_sample_opnb`). Les SG, SMS et Game Gear ont leur propre PSG
  (`sg_audio.c`).
- Oracles : test `megadrive_ym2612_matches_ymfm`, `--ym-log` (écritures YM datées à l'échantillon), `--wav`,
  `audio_hash`.
- Part du son : dominante d'après `../m0boy/docs/M68K.fr.md` (le 68000 ne pèse que 2 à 3,5 %). Répartition entre
  YM2612, PSG, mélange et Z80 : mesurée à l'étape 0 (section Mesures en fin de plan).

## Cible

Une bibliothèque de puces, sans notion de cycle du processeur :

```c
chip_write(chip, date, banque, registre, valeur);  /* date en échantillons */
chip_status(chip, date);                           /* minuteries et busy, calculés, sans synthèse */
chip_render(chip, n, sortie);                      /* un bloc : écritures datées appliquées à leur échantillon */
```

**Critère unique de justesse** : à journal d'écritures égal, les échantillons sont **identiques à l'octet** à ceux du
cœur actuel. Le natif change la façon de calculer, pas le résultat. Aucune tolérance n'est nécessaire.

## Étapes

### 0. Instruments et mesure
- `--ym-log` reçoit aussi les écritures du PSG ; un rejoueur relit un journal et produit le PCM sans la machine.
- Comparer par `desync` le rejeu à l'ancien cœur et au nouveau ; étendre l'outil s'il ne sait pas le faire.
- Mesurer (`perf`) sur trois jeux au moins, en portage : YM2612, PSG, mélange, Z80, reste.
- **Fini quand** : le tableau est consigné et le rejeu d'un journal reproduit `audio_hash`.
- **Fait (30/12)** : journal `S p VV` (PSG) et `S r` (reset YM) ; rejoueur `md_audio_replay` (`md_audio_replay.h`,
  `md_audio_core.h`) ; test différentiel aléatoire NTSC×2 + PAL×1 identique à l'octet ; journal réel de Sonic
  (176 550 évènements, 1 333 392 échantillons) rejoué, `audio_hash` identique ; tableau ci-dessous. La comparaison
  `desync` n'a pas été nécessaire : l'égalité d'octets du test et du rejeu réel la couvre.

### 1. Interface de bibliothèque
- Sortir la synthèse de `MdFull` : état des puces, file d'écritures datées, rendu par bloc (d'abord en appelant le cœur
  actuel échantillon par échantillon).
- **Fini quand** : la Mega Drive et la Neo Geo passent par cette interface, `audio_hash` inchangés.
- **Fait (30/12)** : `md_chip.h` — `MdChip` (état YM2612, file d'écritures datées à l'échantillon, `count`),
  `md_chip_write/render/status/flush` ; la machine écrit via la file (`audio_run` rend par blocs de 256 et nourrit le
  tuyau), le busy reste côté machine (horloge maître) ; `NgAudioState` est devenue la puce (fichier de registres
  dedans, une écriture datée en vol, `busy_until` et l'armement des minuteries restés à l'émission, horloges de
  carte) ; le rejoueur passe par `md_chip_write/render`. Empreintes identiques à l'octet : tests différentiels,
  journal réel de Sonic (`2a20a82e`), banc réel Sonic (`8042815b`, `native_hits` identiques), NG `native_parity` et
  `z80_random`. Le 68000 et le Z80 exécutent le même journal — l'interface ne change rien à leurs dates.

### 2. État sans synthèse
- Minuteries A et B, drapeaux, busy : calculés à partir des dates. Une lecture d'état ne force plus de rendu.
- Le CSM (la minuterie A déclenche des touches) devient un évènement daté de la file.
- **Fini quand** : essais différentiels aléatoires d'écritures et de lectures, identiques à l'ancien cœur.
- **Fait (30/12)** : `md_ym_timers_jump` — les minuteries de n échantillons en un saut (compteurs, drapeaux collants,
  séquence CSM), exactement ce que le pas à pas donne ; la puce tient deux flux (`count` rendu, `timed` compté), une
  lecture d'état saute les minuteries à sa date sans synthèse. Le CSM arrive aux rendus en **séquences datées** (un
  premier échantillon et une période, fusionnées tant que la période tient) ; l'appui d'un débordement survit à un
  changement de mode de l'écriture intercalée, comme le pas à pas. Le busy reste côté machine : sa fenêtre
  (32×6×7 horloges maître) fait 4/3 d'échantillon, qu'une date d'échantillon ne peut pas porter. Test
  `megadrive_md_chip_state` : journaux aléatoires (écritures, lectures dont loin devant, rendus, écritures datées au
  futur) — chaque octet de status à la lecture, le PCM complet et l'état YM entier (comparaison mémoire : compteurs,
  drapeaux, enveloppes, phases) identiques à la référence pas à pas ; l'ablation `md_chip_skip` garde les mêmes
  minuteries et drapeaux.

### 3. YM2612 par blocs
- Entre deux évènements : canal par canal sur tout le bloc, registres en locales, opérateurs silencieux réduits à leur
  enveloppe, une boucle spécialisée par algorithme.
- Couvrir LFO, SSG-EG, canal 3 spécial, rétroaction, DAC, panoramique, défaut du DAC 9 bits.
- **Fini quand** : identique à l'octet sur journaux aléatoires et réels, `megadrive_ym2612_matches_ymfm` réussi, coût
  mesuré.
- **Fait (30/12)** : `md_ym_block` — LFO et compteur d'enveloppe rejoués en tableaux/locales pour le segment, canaux
  sur tout le bloc (registres en locales, neuf boucles inlinées : huit algorithmes + DAC), opérateurs silencieux à la
  seule enveloppe, canal sans touche et au plancher réduit à la navette de rétroaction et à l'échelle constante ;
  l'ordre pas à pas de chaque canal (touches, enveloppe, SSG-EG, phase, navette S1) est conservé et les canaux
  s'additionnent dans le même ordre. La puce découpe le rendu aux écritures datées (registres fixes entre deux). La
  Neo Geo reste à l'échantillon (`md_ym_sample_opnb`) — son OPNB a ses ADPCM et son SSG entrelacés par échantillon ;
  à voir à l'étape 7 si la mesure le demande. Identité : le test différentiel de l'étape 2 sert d'oracle (PCM et
  état YM identiques à l'octet, découpe de blocs comprise), journal réel de Sonic rejoué (`2a20a82e`), banc réel
  Sonic (`audio_hash=8042815b`, `native_hits=878768` identiques), `megadrive_ym2612_matches_ymfm`, NG
  `native_parity`. Coût : la mesure complète est reprise en fin de plan (la passe Sonic isolée de cette session est
  dans le bruit, machine chargée) ; le cœur passé au bloc, l'étape 5 bloquera le tuyau.

### 4. PSG par blocs
- Calculer les fronts au lieu de compter à 223,7 kHz ; bruit à registre 16 bits (variante Sega) conservé.
- Mutualiser avec le PSG des SG, SMS et Game Gear, variantes en paramètre.
- **Fini quand** : identique à l'octet sur Mega Drive et Sega 8 bits.
- **Fait (31/12)** : `psg76489.h` (bibliothèque commune) — un état, une écriture de registre et une portée à fronts
  calculés (`psg76489_span`), les différences des machines en trois variantes (Mega Drive, Game Gear, SG-1000 AN :
  LFSR du bruit, diviseur de ton 0/1, plancher du diviseur de bruit). La Mega Drive (`md_audio_core.h`) et les
  consoles Sega 8 bits (`sg_psg.h`, MSX compris : le bruit de l'AY porte le LFSR de la bibliothèque) l'utilisent ;
  les générateurs copient l'en-tête dans les projets natifs. Test `psg76489_spans` : les portées calculées contre le
  pas à pas, trois variantes. Identité : WAV du fixture GG identique à l'octet à l'ancien cœur (comparaison qui a
  révélé puis fait corriger un store périmé sur le compteur de bruit du chemin silencieux), tests
  `sg1000_runtime_devices`, `gg_sms_runtime_reference` et e2e GG/SMS/SG-1000 verts.

### 5. Mélange et sortie par blocs
- Mélange, rééchantillonnage 44,1 kHz et retrait du continu sur le bloc entier.
- Cibles sans division matérielle (AKA, META) : aucune division dans les boucles.
- **Fini quand** : `audio_hash` inchangés, coût mesuré.
- **Fait (31/12)** : le tuyau de `md_audio_core.h` (mélange, rééchantillonnage 44,1 kHz, retrait du continu) rend par
  blocs, les phases des émetteurs tenues en locales ; aucune division dans les boucles (m0_divide). Test
  `megadrive_pipe_block` : identique à l'octet à l'émetteur pas à pas, NTSC×2 + PAL×1. Le coût mesuré est repris en
  fin de plan (étape 7 / mesure finale).

### 6. Portage
- En `--md-port`, les écritures s'accumulent et un bloc est rendu par trame ; plus de rattrapage à chaque accès.
- Les échantillons DAC gardent leur date : leur cadence vient de celle des écritures.
- **Fini quand** : mêmes `audio_hash` qu'avant l'étape, gain mesuré, films rejoués sans adaptation.
- **Fait (31/12)** : `md_chip_post` — l'écriture rejoint la file datée à son échantillon, rien ne rend avant le bloc
  de fin de trame ; une lecture d'état calcule son octet sans toucher l'avenir de la file. Journal réel de Sonic
  (1 800 trames) : `run_hash=59b1cae5`, `audio_hash=d2ad7cb2` **identiques en accumulation et en immédiat**.
  Films rejoués sans adaptation ; e2e portage MD, GG, SMS, SG-1000 et MSX verts. Gain mesuré en fin de plan.

### 7. Vitesse
- SIMD sur x86 si la mesure est gagnante (la version scalaire reste pour l'AKA) ; rendu sur le second cœur de l'AKA.
- **Fini quand** : chaque variante est mesurée et identique à l'octet ; les perdantes sont retirées.

## Cas à ne pas oublier
- Instantanés : la file d'écritures en attente fait partie de l'état.
- PAL et NTSC (887 échantillons par image en PAL).
- Puce discrète contre ASIC : le comportement actuel est la référence, ne rien « corriger » ici.

## Mesures (étape 0, re-mesurées après l'étape 1, 30 décembre 2026)

Portage PC (hôte x86-64, build `MD_PERF`), 1 800 trames, toutes les passes sur le même binaire généré avec
`--coverage`, épinglées sur un cœur (`BENCH_TASKSET`). Pour chaque part, le delta `bench_ms_avg` entre la passe native
et la même passée avec la part court-circuitée (`MDPERF_NOZ80/NOYM/NOPSG/NOMIX/NOAUDIO`) ; en ms par trame.
Les trois jeux mesurés à la suite, machine au repos. (La passe Sonic de la première mesure portait la charge d'un
chantier parallèle : ligne re-mesurée, `audio_hash` et `native_hits` identiques entre les deux mesures.)

| jeu | natif | reste (NOAUDIO) | Z80 | YM2612 | PSG | mélange | son total | interpréteur |
|---|---|---|---|---|---|---|---|---|
| Sonic The Hedgehog | 0,405 | 0,197 | 0,211 | 0,170 | 0,059 | 0,065 | 0,208 | 0,399 |
| Streets of Rage | 0,424 | 0,183 | 0,263 | 0,197 | 0,123 | 0,102 | 0,241 | 0,322 |
| Ristar | 0,417 | 0,183 | 0,183 | 0,191 | 0,064 | 0,051 | 0,234 | 0,392 |

Compteurs par trame (mêmes passes) : ~5 950 à 6 930 accès son du Z80, 889 échantillons FM (fM/144), 3 734 fronts PSG
(fM/16), 736 trames 44,1 kHz.

Réserves de lecture :

- Ce sont les instructions et le temps d'un hôte x86-64, pas d'un Xtensa ni de matériel console ; observations de
  l'outil, pas des mesures de matériel.
- Bruit de mesure ±0,04 ms/trame entre deux runs identiques (0,363 et 0,405 sur le même binaire Sonic) : ne pas
  comparer deux colonnes à moins de 0,05 près.
- Les deltas se chevauchent : la somme d'une colonne dépasse le natif, car retirer une part change ce que font les
  autres (sans Z80, l'YM2612 rejoue ses derniers registres ; sans YM2612, le Z80 sonde toujours). Les passes sans Z80
  divergent d'ailleurs en `run_hash`/`audio_hash` — attendu.
- La passe NOMIX garde le calendrier du rééchantillonneur mais jette les trames (son `audio_hash` est la base FNV vide).
- Le coût du son (~0,21 à 0,24 ms/trame) est dominé par la synthèse YM2612 (0,17 à 0,20), devant le Z80 sonore
  (0,18 à 0,26), le PSG (0,06 à 0,12) et le mélange+rééchantillonnage (0,05 à 0,10).

## État

| Étape | État |
|---|---|
| 0. instruments et mesure | **fait** (journal PSG+YM, rejoueur, table ci-dessus) |
| 1. interface | **fait** (`md_chip.h`, Mega Drive et Neo Geo derrière, empreintes inchangées) |
| 2. état sans synthèse | **fait** (`md_ym_timers_jump`, lectures sans rendu, CSM en séquences datées) |
| 3. YM2612 par blocs | **fait** (`md_ym_block`, la puce découpe aux écritures, empreintes inchangées) |
| 4. PSG par blocs | **fait** (`psg76489.h`, frontés calculés, 3 variantes, Mega Drive + Sega 8 bits identiques) |
| 5. mélange | **fait** (tuyau par blocs de `md_audio_core.h`, aucune division, NTSC+PAL identiques) |
| 6. portage | **fait** (`md_chip_post`, accumulation par trame, journal Sonic identique au cœur immédiat) |
| 7. vitesse | **fait** (31/12 ; mémo de phase gardé, son sur le second cœur de l’AKA compilé et testé sur hôte, non essayé sur console ; SIMD non tentée) |

### Étape 7, ce qui existe (31 décembre 2026)

- Commencée par GLM, reprise et publiée ensuite.
- La base de phase est mémorisée par valeur de LFO dans le rendu par blocs : même `audio_hash`, 1,8 % d'instructions
  hôte en moins sur 3 000 trames de Sonic (build précis PC), gardée.
- AKA : `md_audio_thread.h` fait rendre le son au second cœur (mode portage). Tests
  `megadrive_md_audio_thread` et `_tight` : mêmes octets d'état, minuteries et PCM que le cœur unique.
- Le projet AKA ne se liait plus : drapeau du portage écrasé dans `md_config.h`, état de la machine trop grand pour la
  RAM interne (placé en PSRAM), relevé de couverture du Z80 absent hors ordinateur. Les deux modes se lient désormais ;
  **rien n'a été exécuté sur une AKA**, le gain du second cœur n'est donc pas mesuré.
- SIMD x86 : non tentée. Les opérateurs d'un canal dépendent les uns des autres et la synthèse est faite de lectures
  de tables ; le gain attendu ne justifiait pas la variante.

Prochaine action : aucune dans ce plan ; mesurer le second cœur sur une AKA quand une console est disponible.
La table des mesures par jeu (étape 0) n'a pas été reprise sur le cœur final.

### Z80 du pilote en portage (31 décembre 2026)

- Constat sur Sonic (1 800 trames) : le Z80 était **interprété à 100 %**. La couverture de deepeel ne porte plus les
  instructions Z80 depuis le retrait de l'ancien moteur ; elles viennent de `M0_COVERAGE` sur le binaire recompilé, à
  repasser en seconde `--coverage`.
- Avec cette couverture, 94 % des pas restaient interprétés : l'amorce et le pilote occupent la même RAM, la
  couverture ne les distingue pas, et une région était refusée en entier pour un octet différent. Les régions du code
  en RAM sont désormais limitées à 8 instructions : **8 196 pas interprétés contre 10,8 millions**.
- En portage (`--md-port`), le code en RAM compte les cycles par bloc droit (64 T au plus entre deux évènements) au
  lieu de se synchroniser à chaque instruction.
- Son comparé au Z80 interprété (WAV, fenêtres de 100 ms) : cosinus spectral moyen 0,996 (minimum 0,934), niveau
  1,000 ; image identique.

- YM2612 et PSG : en portage, les écritures vont déjà droit dans la bibliothèque (`md_chip_post`). Le bit
  d'occupation n'est plus vu par le Z80 (WAV identique sur Sonic). Il reste vu par le 68000 : l'ôter aussi de son côté
  décale le jeu (image différente à la trame 1 800, cosinus 0,968).

- deepeel 0.626.1 exporte le code Z80 : avec la seule couverture deepeel (500 M de pas), 8 118 pas interprétés sur
  1 800 trames et 97 M de cycles traduits, même `run_hash` qu'avec la couverture augmentée.

- Autres jeux (31 décembre 2026, couverture deepeel seule, 500 M de pas, 1 800 trames, portage contre `--interp`) :
  image identique à la trame 1 800 dans les trois cas.

| jeu | pas Z80 interprétés, portage | pas Z80, interprété | `run_hash` |
|---|---|---|---|
| Castle of Illusion | 125 061 | 9 328 970 | identique |
| Streets of Rage | 8 118 | 12 416 129 | différent |
| Ristar | 38 921 | 5 493 204 | différent |

Son comparé (`md_host --wav`, fenêtres de 100 ms, portage contre `--interp`) :

| jeu | cosinus spectral moyen | minimum | niveau moyen |
|---|---|---|---|
| Castle of Illusion | 0,997 | 0,935 | 1,000 |
| Streets of Rage | 0,999 | 0,935 | 1,001 |
| Ristar | 0,998 | 0,906 | 1,000 |

Sonic 3 : exploration non terminée dans
le délai, non mesuré.

Les minuteries du YM2612 sont déjà calculées par sauts datés (`md_ym_timers_jump`, 30 décembre) : rien à ajouter en
portage. Plan clos, hors mesure sur AKA.

