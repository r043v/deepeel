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
| 2. SPC700 en C | **en cours** (contrat partagé `snes_smp_gen.h` extrait côté m0boy, fidèle vérifié identique ; émetteur en écriture) |
| 3. synchronisation | à faire (contournement : 36 horloges par accès) |
| 4. DSP par blocs | à faire |
| 5. transferts | à faire |
| 6. API | à faire |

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
