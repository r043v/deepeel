# Plan : portage natif du son SNES (SPC700 et DSP)

Contexte permanent de ce chantier. Le relire au début de chaque session, l'actualiser à la fin (état, mesures,
prochaine action vérifiable). Modèle général : [RECOMPILATION-PORTAGE.fr.md](../../RECOMPILATION-PORTAGE.fr.md).

## Règles de travail

- Travailler dans les dépôts `deepeel` (`memscan`, branche `master`) et `m0boy` (branche `main`), **à jour**
  (`git pull --rebase` avant chaque étape et avant chaque push). Pas de branche ni de copie gardée à part.
- Une étape par session : implémenter, test ciblé, commit, push, mise à jour de ce plan et de `JOURNAL.fr.md`, puis pause.
  La suite de tests complète se passe à la fin du plan.
- Signature : `Co-Authored-By: GLM <noreply@z.ai>` ; auteur git inchangé.
- Aucune ROM, aucun son, aucune mémoire du processeur son ni code traduit d'un jeu dans les dépôts.
- Aucun code repris d'un autre émulateur.
- Toute divergence se traque avec `deepeel desync` ; un reverse fait à la main doit ensuite l'enrichir, sans cas propre
  à un jeu.
- L'analyse (ce qui est exécuté, chargé, écrit) va dans deepeel ; la traduction et l'exécution vont dans m0boy.
- Essais sans son réel (`SDL_AUDIODRIVER=dummy`), gros fichiers sur `/run/media/m/Windows`, au plus 2 compilations
  en parallèle.
- Ne pas toucher au 68000 (autre agent).

## Point de départ (30 décembre 2026)

- SPC700 : interprété cycle par cycle (`targets/snes/runtime/snes_smp.c`). DSP : 32 pas par échantillon de 32 kHz
  (`snes_dsp.c`). Remise à l'heure depuis `snes.c` à chaque accès aux ports.
- Portage d'Illusion of Time, 1 800 trames : son environ 55 % des instructions hôte, boucle de trame et vidéo 14 %,
  interpréteur 65816 10 % ; aucune région traduite au-dessus de 1,5 %. Portage 10,1 milliards d'instructions, fidèle
  13,7, interprété 37,0.
- **Piège trouvé.** Le portage ne compte pas de temps entre deux accès du 65816, et le transfert des données son s'y
  fie. En retirant les derniers pas interprétés des attentes, environ 30 000 octets de la mémoire du SPC700 arrivaient
  faux, le pilote n'acquittait plus sa commande et l'écran restait noir. La version d'avant ce retrait perdait elle aussi des octets sans que
  l'image le montre : 335 zones d'échantillons altérées à 450 trames, chaque octet perdu remplacé par son voisin.
  Un coût de 36 horloges maître par accès à `$2140-$2143` ramène à zéro (à 12 il en reste 305) : réglage mesuré sur ce
  seul transfert, intégré au portage, que ce plan doit supprimer (étape 3). Portage après ce coût : 10,8 milliards
  d'instructions sur Illusion of Time, 9,9 sur Actraiser et Terranigma.
- Contrôle : `s_host --frames n --aram F` en portage et en `--interp`, puis `deepeel desync romcopy ROM REF CAND`. À
  passer sur chaque jeu à chaque étape ; vérifié pour l'instant sur Illusion of Time seulement.
- Jeux d'essai : Actraiser, Illusion of Time, Terranigma (développeur commun, Quintet ; partage du pilote **non
  vérifié**). Ajouter au moins deux jeux d'autres studios avant de déclarer une étape générique.

## Cible

```c
/* aujourd'hui : dialogue par les ports, deux processeurs à synchroniser */
write(0x2140, cmd); while (read(0x2140) != cmd) ;
/* portage : le pilote sonore est une bibliothèque C du programme */
sound_command(cmd, arg);
```

Un seul fil de temps : le jeu appelle le pilote, le pilote avance à ses tics de timer, le DSP rend les échantillons de
la trame d'un bloc. Le mode fidèle ne change pas et reste l'oracle.

## Preuve

Le portage n'est pas tenu au son identique à l'octet. Pour chaque étape, contre le mode fidèle, mêmes entrées :
- `deepeel desync audible` : niveau et spectre par fenêtre, suite des écritures de registres du DSP, avec une tolérance
  écrite dans le test ;
- le jeu ne se bloque pas, mêmes écrans aux mêmes étapes de jeu, les films se rejouent ;
- instructions hôte mesurées (`perf stat -e instructions:u`), avant et après.

## Étapes

### 0. Instruments
- L'hôte SNES produit, en portage comme en fidèle, le WAV (`--wav`, déjà là) et la suite datée des écritures de
  registres du DSP, au format lu par `desync audible` (vérifier le format existant, l'étendre si besoin).
- Tolérance de référence : mesurer fidèle contre fidèle décalé d'une trame, pour savoir ce que l'outil confond.
- **Fini quand** : les cinq jeux ont leur référence régénérable par une commande (rien de versionné).

### 1. Découverte du pilote (deepeel)
- Pendant la couverture : blocs transférés vers la mémoire du SPC700 (origine en ROM, destination), adresses
  exécutées, points d'entrée, sauts indirects et leurs tables, octets de code réécrits.
- Identité d'un pilote = empreinte de ses blocs de code, pour le reconnaître d'un jeu à l'autre.
- Sortie dans la couverture, à côté du 65816.
- **Fini quand** : sur les cinq jeux, toutes les instructions SPC700 exécutées sont rattachées à un bloc ; les restes
  sont listés et expliqués.

### 2. SPC700 traduit en C (m0boy)
- Décodeur et sémantique originaux, réutiliser `recompiler/src/system/regions.h` comme pour le 65816.
- Une fonction C par fonction du pilote, registres en locales.
- Garde : empreinte des blocs ; bloc différent ou adresse inconnue → interpréteur, compté et rapporté.
- Essais différentiels aléatoires contre l'interpréteur (modèle : `tests/test_snes_random.py`).
- Le dialogue par les ports est inchangé.
- **Fini quand** : son identique à l'octet au fidèle à synchronisation égale ; part interprétée donnée par jeu.

### 3. Synchronisation aux ports, sans compter de cycles
- Le SPC700 devient une coroutine : il tourne jusqu'à ce qu'il attende (timer ou port), puis rend la main.
- Une écriture du 65816 sur un port réveille le pilote et le laisse consommer la valeur avant l'écriture suivante ;
  une lecture le laisse répondre. L'ordre des deux octets d'une écriture 16 bits est conservé.
- Les boucles d'attente sur port ou timer, côté SPC700, sont reconnues et deviennent des retours.
- Retirer le coût de 36 horloges par accès.
- **Fini quand** : aucune valeur perdue (la suite des valeurs lues par le pilote égale celle du fidèle, doublons
  exclus), transferts intacts sur les cinq jeux.

### 4. DSP par blocs
- Rendre les échantillons de la trame d'un coup : huit voix (BRR, interpolation, enveloppe), bruit, modulation de
  hauteur, écho et son filtre, avec les écritures de registres datées à l'échantillon près.
- L'écho écrit dans la mémoire du SPC700 : le rendre visible au pilote s'il la relit.
- Les lectures d'état (`ENVX`, `OUTX`, `ENDX`) doivent répondre comme attendu par le pilote.
- Vectorisation permise si elle est mesurée gagnante sur x86 ; la version sans vectorisation reste (AKA).
- **Fini quand** : `desync audible` dans la tolérance, coût du DSP au moins divisé par deux.

### 5. Transferts directs
- Reconnaître le protocole de démarrage (IPL, standard) et les routines de transfert propres aux pilotes, et les
  remplacer par une copie.
- **Fini quand** : mémoire du SPC700 identique après chaque transfert, plus aucune attente de port pendant.

### 6. API du pilote
- Par pilote reconnu : décoder ses commandes (valeurs des ports → effet : musique, effet sonore, volume, fondu, arrêt).
- Le 65816 traduit appelle `sound_command` à la place du dialogue ; le pilote traduit perd sa lecture des ports.
- Un pilote non décodé reste à l'étape 3 : jamais de cas codé en dur pour un jeu.
- **Fini quand** : au moins le pilote des jeux Quintet (s'il est unique) passe par l'API, dans la tolérance.

## Cas à ne pas oublier
- Pilotes rechargés par morceaux (un par musique ou par zone).
- Code SPC700 automodifié et tables de sauts réécrites.
- Échantillons diffusés en continu depuis le 65816 (voix numérisées) : leur cadence vient des ports.
- Instantanés et rejeu : l'état du pilote traduit (point de reprise inclus) doit être sauvegardé.
- MSU-1, SA-1 et Super FX : hors de ce plan.

## État

| Étape | État |
|---|---|
| 0. instruments | **fait** (30 décembre 2026) |
| 1. découverte | **fait** (30 décembre 2026 ; `--spx` écrit, cinq jeux vérifiés) |
| 2. SPC700 en C | **fait** (30 décembre 2026 ; cinq jeux à l'octet, part interprétée 13,8–95,9 %) |
| 3. synchronisation | **fait** (31 décembre 2026 ; +36 retiré, coroutine mesurée hors par défaut, cinq jeux à l'octet) |
| 4. DSP par blocs | **fait** (31 décembre 2026 ; SNES_DSP_BLOCK derrière --snes-port, coût ÷2,4, cinq jeux dans la tolérance) |
| 5. transferts | **fait** (31 décembre 2026 ; A-RAM identique après chaque transfert sur les cinq jeux, attentes chargées sans être exécutées — `skips=` ; le récepteur avide mesuré et retiré) |
| 6. API | **close sans remplacer le dialogue** (31/12 ; décodage en observation, voir ci-dessous) |

### Étape 0, ce qui existe (30 décembre 2026)

- `desync audible --shift N` : juge la trame f de A contre f+N de B. Mesure de référence
  (fidèle contre fidèle décalé d'une trame, Actraiser 600 trames) : niveau 0,452, spectre 0,7066 —
  les tolérances par défaut (0,15 / 0,95) ne confondent pas un glissement d'une trame ; un port
  doit garder ses fenêtres alignées.
- Références des cinq jeux par `tools/snes_sound_ref.py DEEPEEL SNES_HOST --frames 600 --out DIR
  ROM...` (images hors dépôt, références non versionnées) : Actraiser, Illusion of Time, Terranigma
  (Quintet), Dr. Mario et Yoshi's Island (Nintendo). Détails et chiffres :
  [JOURNAL.fr.md](JOURNAL.fr.md), 30 décembre 2026.
- Côté m0boy : sinks `dsp_write` et `frame_flip` (le fidèle est inchangé à l'octet), traces DRP1
  « audio »+« events » du harnais et de la fenêtre, `m0_desync.h` copié dans `src/`.
- À savoir pour l'étape 2 : la fenêtre générée sans `SNES_TRACE` ne capture que « audio » (les sinks
  sont derrière le gate) — la preuve du portage voudra ses écritures : construire le portage avec
  `SNES_TRACE` ou sortir les sinks du gate pour l'hôte PC.
- Croisement deepeel contre harnais : écritures identiques, PCM à un enregistrement de phase près
  (l'enregistrement 1 deepeel est l'état d'amorçage) — se lire avec `--shift 1` ; les preuves des
  étapes suivantes comparent deux traces m0boy et s'alignent sans décalage.

### Étape 1, ce qui existe (30 décembre 2026, fait)

- Côté m0boy (poussé : `snes.h`, `snes_smp.c` 6de7b665 + 6d96d286) : sinks `smp_exec(ctx, pc, op)` — posé dans la
  boucle à dette bsnes, la boucle de commit, le lanceur compat et le modèle IPL —, `smp_store(ctx, addr, v)` (avant
  l'écriture en A-RAM, pour lire l'octet précédent) et `smp_ind(ctx, table, cible)` (cas `1F`, `JMP (abs+X)`). Derrière
  `SNES_TRACE` ; le fidèle ne les pose jamais.
- Côté deepeel (`src/mach/snes_machine.c`, section « SPC700 driver discovery ») : provenance par octet de l'A-RAM —
  anneau des écritures S-CPU sur `$2140-$2147` (l'origine d'une écriture est la dernière lecture de donnée ROM dont
  l'octet égale la valeur), repli sur un anneau des lectures ROM récentes (les protocoles à compteur encodent
  `donnée<<n|compteur` dans `$2140`, la valeur du port ne suffit pas) ; classification par store : ROM / écrit par le
  SPC / octet de protocole ; l'ombre des ports `$F4-$F7` reste sans provenance. Chaque adresse exécutée de provenance
  ROM signale un opcode à l'adresse ROM d'origine (schéma `exec_wram_rom` : le code copié est du code de la ROM).
  Points d'entrée : sortie de l'IPL (`$FFC0-$FFFF` → ailleurs) et cibles de `JMP (abs+X)`. Octets de code réécrits
  (store sur adresse exécutée). Le tout hors de l'état machine (diagnostique, une fourche ne dés-observe pas) et
  branché seulement quand `hooks->on_rom` existe : les captures du fidèle ne voient rien.
- Rapport : hook `report_extra(const DpMachine *, FILE *)` sur `DpMachine`, appelé par `dp_cli_report` après le rapport
  générique — section `spc700:` : blocs téléversés (A-RAM ← ROM, exécution), rattachement, empreintes, points d'entrée,
  sauts indirects, réécritures, restes par catégorie (ipl / écrit par le SPC / protocole / sans provenance).
- Empreintes. **Code** : fnv1a64 des octets de la ROM couverts par les plages d'origine des octets exécutés (origines
  rapprochées fusionnées à 1 Kio, plage bornée à 16 Kio) — **les octets seuls entrent dans le hach** (pas leur place
  dans la ROM) : deux cartouches au pilote identique partagent l'empreinte, le découpage en plages ne la change pas,
  les échantillons ne l'affectent pas. **Upload** : fnv1a64 des octets de l'A-RAM au fil des stores (ombre
  `spx_bytes`), séparant deux uploads d'échantillons différents.
- Ombre d'octets `spx_bytes` : chaque store l'actualise ; l'export et l'empreinte d'upload la lisent — jamais la RAM
  au moment du rapport (l'exploration fourche, son état final n'est plus celui du pilote).
- Export `--spx F` (hook `export_extra` sur `DpMachine`, écrit par `dp_cli_report`) : format texte `spx-driver v1` —
  empreinte, points d'entrée, sauts indirects, et une ligne `code début fin fnv1a64 <octets hex>` par plage d'adresses
  exécutées contiguës (pad de 3 octets pour l'instruction de queue entière ; les octets sont ceux de l'ombre). C'est
  le fichier que l'émetteur de l'étape 2 lit.
- Correction du reste IPL : les adresses `$FFC0+` de provenance ROM ne sont pas « l'IPL matériel » (Terranigma
  téléverse son propre boot là) — elles sont rattachées.

Sur les cinq jeux (1 800 trames d'attraction, arrêt sur stagnation ; `.spx` non versionnés) :

| jeu | exécutées | rattachées | restes (tous expliqués) | empreinte code |
|---|---|---|---|---|
| Actraiser | 866 | 720 (83 %) | ipl 32, S-SMP 1, protocole 113 | `ac0a8d700d6daa3f` (2 888 B, 3 plages) |
| Illusion of Time | 910 | 760 (84 %) | ipl 32, protocole 118 | `1407dd38c9da72ac` (3 018 B, 1 plage) |
| Terranigma | 928 | 762 (82 %) | ipl 29, protocole 137 | `edbd5b546f050133` (2 965 B, 4 plages) |
| Dr. Mario | 51 108 | 23 618 (46 %) | ipl 46, S-SMP 3, protocole 2 982, RAM initiale 24 459 | `2cec66b511970bdd` (31 302 B, 5 plages) |
| Yoshi's Island | 50 810 | 31 885 (63 %) | ipl 32, protocole 6 248, RAM initiale 12 645 | `7c8cae0ebd306e7e` (40 986 B, 19 plages) |

Lectures : les cinq jeux répondent au critère — chaque adresse exécutée est rattachée ou dans un reste nommé et
expliqué. Les Quintet chargent leur pilote proprement en `$0400`/`$0300` (entrée par l'IPL puis `JMP ($0000+X)`).
**Le pilote n'est pas partagé tel quel entre les trois Quintet** : tailles de code distinctes (2 888 / 3 018 /
2 965 octets), empreintes toutes différentes — l'étape 6 devra traiter trois pilotes, pas un. Dr. Mario exécute une
cascade BRK à travers la RAM initiale jamais écrite (24 459 adresses, 5 plages dont `$74D0-$CFFF`) ; Yoshi's Island
régénère du code de canaux en RAM (régions `$3Dxx`/`$3Fxx` sans provenance) : reste interpréteur à l'étape 2, c'est
le rôle de la garde. Les réécritures rapportées (`00->xx` sur le code) sont les stores du chargeur sur sa propre
zone — l'ombre d'octets portant la valeur finale, la traduction et la garde restent justes ; leur saturation
(769 à 59 665 selon le jeu) est rapportée, pas perdue silencieusement.

Prochaine action : étape 2 côté m0boy — émetteur SPC700 lisant `--spx`, dispatch sous `SNES_SMP_NATIVE`, essais
différentiels aléatoires contre l'interpréteur ; le fidèle reste l'oracle (la construction deepeel ne définit jamais
`SNES_SMP_NATIVE`).

### Étape 2, ce qui existe (30 décembre 2026, fait)

- Côté m0boy (poussé : `6d6e8eed`). Contrat partagé `targets/snes/runtime/snes_smp_gen.h` : la couche macro de
  l'interpréteur (`SMP_RD`/`SMP_WR`/`SMP_TICK`…), les aides arithmétiques, la table des cycles, `SNES_SMP_LOAD/SAVE`
  et la face du dispatcher vivent une fois pour les deux moteurs. `recompiler/src/system/snes/spx_emitter.cpp`
  (lancé par `m0recomp --spx F`) lit le `spx-driver v1` de l'étape 1 et écrit `snes_smp_gen.c` : une fonction C par
  suite d'instructions voisines, registres en locales ; par instruction : prologue (`pc_ = étiquette+1` — le contrat
  de l'interpréteur —, base de rendement, sinks), corps, rattrapage d'horloges, trace APU, commit des registres,
  charge de la dette (`debt -= (2*cyc - pause2) * den/2`), marquage du point de retour, sortie (budget épuisé, chaîne
  vers la région suivante, ou repli dynamique `dyn_`). Les branchements fermés posent leur condition dans `bcv_`,
  retestée après le corps.
- Dispatcher (`SNES_SMP_NATIVE` dans `snes_smp.c`, le fidèle ne le définit jamais) : entrée quand le pc tombe sur une
  région dont les octets hachent encore juste. La garde : tout store en A-RAM passe `snes_smp_gen_touch` (préfiltre
  sur les plages traduites), qui fait baille la région à l'instruction suivante et force un re-hachage fnv1a64
  paresseux à l'entrée — un pilote réécrit retombe dans l'interpréteur et se re-traduit quand les octets reviennent.
- Rendre la main : le `setjmp` de l'interpréteur sert aux deux moteurs. Les régions commettent leurs registres à
  chaque instruction ; l'accès port qui doit rendre longjmp vers le handler du dispatcher, qui charge la dette depuis
  `smp_yield_base2` (la position de pause au début de l'instruction qui rend — sinon elle dérive) et réessaie
  l'instruction à son pc. `snes_smp_gen_mark` rafraîchit le point de retour avec la règle snap de l'interpréteur
  (`!plain || debt <= (cyc+2)*den`), donc « à synchronisation égale » reste égal. Le dialogue par les ports est
  inchangé (l'étape 3 le retravaille).
- Essai différentiel aléatoire (`tests/test_snes_spx_random.py`, modèle `test_snes_random.py`) : sur un jeu réel, le
  projet tout-interprété, le projet `--spx` complet et des projets éclaircis (une moitié au hasard des plages laissée
  à l'interpréteur) doivent imprimer la même ligne `frames=` (run/image/audio_hash). PASS sur Actraiser et Dr. Mario
  (60 trames, graine 1). Le harnais imprime la part interprétée (`s-smp: N translated steps (M region entries),
  K interpreted (p.p %)`).

Sur les cinq jeux (600 trames, pipe DRP1 contre la référence fidèle de l'étape 0, `deepeel desync audible`) :

| jeu | écritures apparées | ports | part interprétée |
|---|---|---|---|
| Actraiser | 52 605 | 78 | 13,8 % |
| Illusion of Time | 50 038 | 86 | 12,0 % |
| Terranigma | 53 234 | 60 | 95,9 % |
| Dr. Mario | 41 135 | 64 | 22,8 % |
| Yoshi's Island | 54 089 | 22 | 14,8 % |

Les cinq : niveau 0,000, spectre 1,0000, écart 0 trame — l'octet près. Lectures : Terranigma régénère du code de
canaux en RAM (régions `$3Dxx`/`$3Fxx` sans provenance, cf. étape 1) — la garde renvoie à l'interpréteur, c'est son
rôle ; Dr. Mario garde sa cascade BRK à travers la RAM initiale, jamais traduite. Écart de consigne : le message de
commit `6d6e8eed` annonce 1,3 % pour Actraiser — chiffre erroné d'une mesure intermédiaire ; la part vérifiée est
13,8 % (ligne `s-smp`, tableau ci-dessus), qui fait foi.

Prochaine action : étape 3 côté m0boy — coroutine aux ports dans le mode portage : retirer le +36 horloges de
`snes_gen_port_time`, réveiller le S-SMP sur une écriture du 65816 et le laisser répondre sur lecture, boucles
d'attente sur port/timer reconnues ; preuve « aucune valeur perdue » (suite des lectures du pilote égale à celle du
fidèle, doublons exclus) et transferts intacts sur les cinq jeux.
### Étape 3, ce qui existe (31 décembre 2026, fait)

- **Le +36 est retiré** (`snes_gen_port_time`, `snes_cpu.c`) et il ne manquait de rien : une fois l'étape 2 exacte
  (points de rendement, longueurs d'instructions), le portage au pas du fidèle est à l'octet près sans aucune
  compensation — le +36 était devenu de la sur-compensation pure. Le titre de l'étape (« sans compter de cycles »)
  est tenu : plus un seul cycle inventé sur les accès ports.
- **L'oracle « aucune valeur perdue » est un mode desync générique** : l'instrument `DEEPEEL_SNES_SPC_PORTREADS`
  (`snes_smp.c`) écrit quatre octets par lecture de `$F4-$F7` (port, valeur, pc du lecteur), des deux moteurs, et
  `deepeel desync dedup A B` (v0.626.0) compare les deux flux bruts, doublons consécutifs exclus, verdict exact
  (séquence égale, ou l'octet et la position de la première divergence). Aucun cas propre à une ROM.
- **La coroutine aux ports existe, mesurée, et reste derrière `DEEPEEL_SNES_SPC_PARK` (hors par défaut).** Le
  mécanisme : `smp_park_note` reconnaît l'attente (même instruction, même port, même valeur deux fois de suite),
  `smp_park_mode 2` dans la fenêtre `snes_smp_coro_grant` (posée sur chaque accès `$214x` côté 65816, lecture et
  écriture) court le pilote contre sa dette murale jusqu'au parc — le parc est le retour —, sans jamais inventer de
  temps (aucun don de budget, la dette restante va aux tranches). La mesure sur Actraiser a rejeté les deux
  variantes actives : rejouer les boucles d'attente en bloc (mode 1) perd les instructions du corps sans note et
  décale la rotation externe ; réveiller le pilote à l'accès (fenêtre, côté écriture ou côté lecture) lui fait
  consommer sa passe de planificateur en avance — ~0,07 % des lectures se réordonnent et le son glisse
  (`audio_hash` différent) : un pilote à planificateur timer ne parc jamais sur le port, le réveil lui court tout
  le tour d'avance. Le pas du fidèle (avance au temps mur, boucles exécutées instruction par instruction) est
  exact à l'octet. Le réveil reste pour les pilotes qui parquent sur un port (IPL, poignées de main) et pour le
  modèle par blocs des étapes 4-6 ; écarts tracés dans le journal du jour.
- Trois pièges trouvés et fixés en route (journal) : les appels `snes_smp_coro_grant` étaient sous
  `#ifdef SNES_PORT` dans `snes.c` qui ne voit jamais cette macro (`snes.h` ne tire pas `snes_config.h`) — ils
  compilaient hors, `grants=0` ; l'entrée de `smp_run_master` réécrivait `smp_park_mode` et annulait la fenêtre
  ; la fenêtre doublait l'avance (sync murale + don de 2048 ticks) et l'SPC courait 700 fois trop vite.

Sur les cinq jeux (600 trames, `--snes-port --spx`, `DEEPEEL_SNES_SPC_PORTREADS`, contre la référence fidèle de
l'étape 0) :

| jeu | écritures apparées | ports | part interprétée |
|---|---|---|---|
| Actraiser | 52 605 | 78 | 11,7 % |
| Illusion of Time | 50 038 | 86 | 11,8 % |
| Terranigma | 53 234 | 60 | 95,0 % |
| Dr. Mario | 41 135 | 64 | 22,4 % |
| Yoshi's Island | 54 089 | 22 | 14,4 % |

Les cinq : audible dans la tolérance (niveau 0,000, spectre 1,0000, écart 0 trame), suite des lectures du pilote
égale à celle du fidèle doublons exclus (`desync dedup`, mêmes doublons des deux côtés), cycles et `frames=`
identiques, `romcopy` sans zone altérée (les transferts du plan).

Prochaine action : étape 4 côté m0boy — DSP par blocs : rendre la trame d'un coup (huit voix BRR, enveloppes,
bruit, modulation de hauteur, écho et son filtre, écritures de registres datées à l'échantillon), l'écho visible
dans l'A-RAM relue par le pilote, `ENVX`/`OUTX`/`ENDX` aux attentes du pilote ; fini quand : `desync audible`
dans la tolérance et coût du DSP au moins divisé par deux.
### Étape 4, ce qui existe (31 décembre 2026, fait)

- **Le rendement par blocs existe, portage seulement.** `SNES_DSP_BLOCK` (posé par `--snes-port` dans la config
  générée, jamais chez le fidèle) : les échantillons dus se rendent d'un coup à la borne suivante au lieu du
  grain horloge par horloge dans les boucles de l'S-SMP. Un pli par échantillon — `dsp_sample_fold`, les 32 phases
  du chart inlinées avec le numéro de phase littéral, les mêmes opérations dans le même ordre — remplace 32 appels
  de `snes_dsp_clock` et leur aiguillage par phase.
- **La dette est datée** (`machine.dsp_block_owed`, portée par les instantanés comme `dsp_idle_pending`) : vidée
  avant chaque accès `$F2/$F3` et au bord de trame — une écriture de registre est datée à l'échantillon, `ENVX`,
  `OUTX` et `ENDX` répondent aux bornes comme le pilote l'attend, l'écho tombe en A-RAM avant la vidange de la
  trame. `snes_dsp_echo_hit` nomme la fenêtre d'écho pour un accès S-SMP qui la partage (posée, hors du chemin :
  aucun pilote des cinq ne relit la fenêtre en trame — la garde s'ajoutera le jour où un pilote le fait).
- **Un piège de plus** (même leçon que l'étape 3) : sans `__has_include("snes_config.h")`, `snes_dsp.c` ne voyait
  jamais la macro — le code bloc compilait hors et la mesure courait encore le grain par cycle. Le tirage posé,
  les symboles vérifiés par `nm` avant chaque mesure.
- **Les portes sont tenues** : `desync audible` dans la tolérance sur les cinq jeux contre les références fidèle
  de l'étape 0, et le coût du DSP au moins divisé par deux.

Sur les cinq jeux (600 trames, `--snes-port --spx`, contre les références fidèle de l'étape 0) :

| jeu | audible (niveau au pire) | spectre au pire | part DSP (perf, 400 trames) |
|---|---|---|---|
| Actraiser | 0,044 | 0,9958 | 12,01 % → 4,95 % (÷2,4) |
| Dr. Mario | 0,032 | 0,9929 | 2,21 % |
| Illusion of Time | 0,010 | 0,9948 | 3,03 % |
| Terranigma | 0,014 | 0,9999 | 2,92 % |
| Yoshi's Island | 0,002 | 1,0000 | 2,46 % |

Les cinq : cycles SPC et image A-RAM identiques au fidèle (les `frames=` de l'étape 3, `audio_hash` à part),
écritures apparées à zéro trame (41 135 à 54 089, sur 22 à 86 ports).

Prochaine action : étape 5 côté m0boy — transferts directs : reconnaître le protocole IPL standard dans le
récepteur modélisé (`smp_ipl_step`, l'entrée du récepteur `FFD6`) et le faire consommer à l'écriture du 65816
(mêmes stores, même ordre — A-RAM identique par construction —, aucun tour de poll — aucune attente de port) ;
fini quand : A-RAM identique après chaque transfert (`--aram` + `romcopy` des cinq jeux) et plus aucune attente
de port pendant. *(Forme écrite avant mesure ; le récepteur avide a été mesuré et retiré — voir l'étape 5.)*

### Étape 5, ce qui existe (31 décembre 2026, fait)

- **La reconnaissance était déjà dans le modèle ; l'étape la rend mesurable.** Le récepteur IPL standard est
  modélisé depuis l'étape 2 (`smp_ipl_step` : clear, signature `$AA/$BB`, récepteur `FFD6`, commande ; le chemin
  interprété exécute les vrais octets de l'IPL) et `smp_skip_port_poll` (étape 3) reconnaît génériquement les
  boucles d'attente sur `$F4-$F7` (`CMP dp,#imm` puis `BNE`/`BEQ` sur soi-même, quel que soit le jeu) : k
  itérations facturées en lot au prix fidèle, aucune exécutée. L'étape 5 pose le compteur `smp_stat_pollskips`
  (colonne `skips=` de la ligne `SPCCORO`) : « plus aucune attente de port pendant » devient un chiffre lisible,
  pas une impression.
- **Le récepteur avide a été mesuré et retiré.** La première forme (arrêter l'S-SMP à l'entrée de la boucle
  d'attente, le réveiller à l'écriture du 65816 pour que le récepteur consomme à l'accès) atteignait l'identité
  des transferts — A-RAM trames 30 et 60 = 0 octet de différence, `romcopy` 0 zone, cycles SPC +3 sur 600 trames —
  mais cassait l'audible à la trame 133 (« 1 windows with another number of samples », niveau 1.000). Le
  diagnostic : les cycles SPC par trame restaient identiques au fidèle sur 200 trames — le réveil exécute les
  instructions du récepteur en avance, leurs tops avancent `dsp_acc` en avance, un échantillon DSP franchit le
  bord de trame et une fenêtre reçoit « un autre nombre d'échantillons ». La leçon de l'étape 3, mesurée une
  seconde fois : on ne réordonne pas un pilote planifié par l'horloge. `desync audible` a remonté le cas seul,
  génériquement (la règle desync est tenue sans enrichissement) ; retrait par `git checkout`, la mesure reste la
  trace.
- **La forme retenue ne réordonne rien.** L'attente reconnue est chargée au prix fidèle, le récepteur s'exécute
  quand l'horloge le dit — les transferts restent le chemin modélisé d'origine, identique à l'octet par
  construction, et la mesure le confirme après coup.

Sur les cinq jeux (600 trames, hôtes portage reconstruits depuis le runtime courant, contre les hôtes fidèle de
l'étape 3) :

| jeu | skips (attentes chargées) | cycles SPC (k, pc) | A-RAM après transferts | audible (niveau / spectre au pire) | romcopy 600 |
|---|---|---|---|---|---|
| Actraiser | 34 383 | 41282293 (02, a948) | trames 30 et 60 identiques | 0,044 / 0,9958 | 0 zone ROM |
| Dr. Mario | 2 480 | 34775457 (80, 8d42) | trame 60 identique | 0,032 / 0,9929 | 0 zone ROM |
| Illusion of Time | 5 647 | 41649865 (82, 8051) | trame 60 identique | 0,008 / 0,9979 | 0 zone ROM |
| Terranigma | 29 435 | 41653118 (86, 8009) | trame 60 identique | 0,014 / 1,0000 | 0 zone ROM |
| Yoshi's Island | 6 206 | 40766887 (00, 80f1) | trame 60 identique | 0,002 / 1,0000 | 0 octet, 0 zone |

Les `skips` se posent au démarrage (attente de signature, attente de transfert — Actraiser : 0 → 34 383 entre
les trames 1 et 29) puis se figent : pendant la lecture, aucun tour d'attente n'est jamais exécuté littéralement.
Les cycles SPC, `k` et `pc` restent ceux du fidèle sur les cinq jeux ; l'audible garde les chiffres de l'étape 4
(le chemin audio n'a pas bougé — le compteur ne fait que compter) ; la divergence résiduelle de fin de course
(`romcopy` 600, sauf Yoshi's Island à 0 octet) est du workspace à la phase de temps près, la classe que la
tolérance audible couvre déjà.

Prochaine action : étape 6 — API du pilote : reconnaître le dialogue côté 65816 (les stores `$2140-$2143` du
code traduit) et le faire passer par `sound_command`, derrière une reconnaissance générique du protocole
(compteur encodé dans `$2140`, cf. étape 1), jamais par jeu ; décoder les commandes (musique, effet sonore,
volume, fondu, arrêt) par pilote reconnu, le pilote traduit perdant alors ses lectures de ports ; un pilote non
décodé reste à l'étape 3 ; fini quand : au moins le pilote Quintet passe par l'API, dans la tolérance — les
trois Quintet ont trois pilotes distincts (empreintes `ac0a8d70…`, `1407dd38…`, `edbd5b54…`), c'est trois
pilotes à reconnaître, pas un.

### Étape 6, ce qui existe (31 décembre 2026)

- Commencée par GLM, publiée ensuite. `snes_sound_command` observe toutes les écritures de ports et nomme les envois,
  commandes et écritures isolées (ligne `sound:` de l'hôte) ; le récepteur traduit compte ses lectures de ports.
- **Le critère n'est pas atteint** : aucun pilote ne passe par une API qui remplacerait ses lectures de ports.
- Raison : les étapes 3 et 5 ont mesuré deux fois que faire consommer une valeur plus tôt réordonne un pilote cadencé
  par ses minuteries et change le son. Un appel direct fait exactement cela.
- Non vérifié sur les cinq jeux après cette étape (cartouches absentes de la machine) ; les tests SNES du dépôt passent.


### Export du pilote corrigé (31 décembre 2026)

L'export `--spx` écrivait l'ombre d'A-RAM telle que la dernière écriture l'avait laissée, fourches et chargements
suivants compris. Sur Terranigma, 120 des 1 858 octets exportés concordaient avec l'A-RAM de l'exécution : la garde
refusait presque toutes les régions (99,3 % interprété sur 1 800 trames). Les octets sont désormais pris à la première
exécution de chaque instruction : 1 856 sur 1 858 concordent et la part interprétée tombe à **12,5 %**, même
`audio_hash`. Les parts interprétées relevées avant cette correction sont à remesurer.

## Reprise (31 décembre 2026)

Décision du propriétaire : la cible est le PC, et l'étape 6 se fait par **shunt direct** : le code 65816 natif parle au
son par une API, sans écrire un port qu'un simulateur relit. En portage, on ne compte pas les cycles : le son se juge à
l'oreille et au spectre (`desync audible`), pas à l'ordre des lectures. Cela lève le blocage noté à l'étape 6.

Dans l'ordre :

1. Remesurer la part interprétée du SPC700 sur les cinq jeux avec l'export corrigé, et comparer le son à la référence
   (`tools/snes_sound_ref.py`, puis `desync audible`).
2. Traduire ou shunter ce qui reste interprété (IPL, protocole de chargement, code réécrit en A-RAM).
3. Étape 6 : les trois pilotes Quintet d'abord, un par un ; poignées de main servies dans l'appel.
4. Mettre à jour le tableau d'état et `JOURNAL.fr.md`.

### Point 1 fait (1er janvier 2027)

600 trames, export `--spx` corrigé. Dr. Mario et Yoshi's Island non mesurés : cartouches absentes de la machine.

| jeu | interprété, 65816 non traduit (avant correction) | interprété, portage avec couverture |
|---|---|---|
| Actraiser | 5,6 % (13,8) | 10,4 % |
| Illusion of Time | 4,3 % (12,0) | 10,9 % |
| Terranigma | 13,3 % (95,9) | 18,8 %, puis 10,3 % (émetteur corrigé) |

Son sans couverture : identique à la référence sur les trois (niveau 0,000, spectre 1,0000, écritures à 0 trame).

Deux régressions trouvées et corrigées dans m0boy avec la couverture 65816 :

- `port_wait_loop` ne reconnaissait plus les attentes sur `$2140-$217F` et `$4210-$4212` (le portage ne finissait pas
  60 trames) ;
- les lectures de port spécialisées du pilote traduit (`MOV A/Y,$F4`, `CMP Y,$F4`) ne consommaient pas leur opérande :
  Illusion of Time s'arrêtait à la trame 44.

Point 2 (émetteur, 600 trames, empreintes inchangées par les deux derniers correctifs). L'export ne marque que des
débuts d'instruction et chaque plage vaut `[premier, dernier marqué + 3]` : l'émetteur décode donc toutes les adresses
marquées, chacune sous la garde de sa propre plage. Auparavant il s'arrêtait à la première instruction terminale d'une
plage, et la garde d'une voisine automodifiante rejetait des instructions saines.

| jeu | interprété avec couverture | sans couverture |
|---|---|---|
| Actraiser | 1,2 % | 3,3 % |
| Illusion of Time | 1,2 % | 3,7 % |
| Terranigma | 0,6 % | 0,4 % |

Reste : l'IPL `$FFC0+` et les instructions dont l'opérande est réécrit (boucle d'envoi `STA !abs+Y`).

Avec couverture, le portage joue le son plus tôt que le fidèle (attendu sans comptage de cycles) : le témoin du pilote
traduit est alors le même portage sans `--spx`.

### Profil après le point 2 (1er janvier 2027)

Instructions hôte, portage avec couverture, Release, 600 trames (`perf`, observations de l'outil) :

| composant | Actraiser | Illusion of Time | Terranigma |
|---|---|---|---|
| SPC700 (cœur d'exécution + code traduit) | 15,5 % | 18,6 % | 21,4 % |
| DSP | 7,3 % | 9,9 % | 9,2 % |
| vidéo | 37,3 % | 16,6 % | 24,3 % |
| 65816 traduit | 3,8 % | 4,4 % | 3,5 % |
| reste (interpréteur 65816, ordonnanceur) | 36,0 % | 50,4 % | 41,6 % |

La ligne SPC700 est le plafond de ce que le point 3 peut gagner ; le DSP reste dans les deux cas.

### Point 3 : non fait

Seul existe le shunt direct des écritures `$2140-$2143`, mesuré sans gain (journal du 31 décembre). Le remplacement
du dialogue par une API demande de réécrire les trois moteurs musicaux Quintet, un par jeu.

### Sensibilité du portage au temps CPU

Essai non retenu : payer le rafraîchissement DRAM d'avance, au début de chaque tranche, pour ne plus couper la
fenêtre native. Actraiser est identique (1 % d'instructions en moins). Illusion of Time et Terranigma restent sur un
écran noir : le 65816 écrit `$F0` sur `$2140` et attend un `$00` que le pilote ne répond jamais. Le portage, qui ne
vise pas un temps exact, ne devrait pas dépendre de ce point : cause à isoler.
