# Plan : NiGHTS natif PC — reprise du 20 décembre 2026 (13h40)

[Guide du natif PC](NATIF.fr.md) · [Plan de recompilation d'origine (lots 0 à 5)](RECOMPILATION.fr.md) ·
[État de reprise](AVANCEMENT.fr.md) · [État de la plateforme](README.fr.md)

Ce fichier est le point d'entrée de la reprise. Il décrit l'organisation, l'état exact des
arbres, les décisions, les paquets de travail et leurs preuves. Les nombres sont des
**observations de l'outil** sur cette machine (Ryzen 7 PRO 6850H, gouverneur `powersave`,
disque `/home` à 98 %), pas des mesures de matériel.

## 0. Organisation de la reprise

- **Superviseur** (cette session) : découpe, lance chaque paquet par un sous-agent, vérifie
  les preuves lui-même, puis **commit + push + doc à chaque avancée probante** (demande du
  propriétaire). Un commit d'agent porte `Co-Authored-By: GLM <noreply@z.ai>`.
- **Sous-agents** : `glm54` pour les paquets difficiles, `flash` (GLM-5.3-Flash) pour les
  paquets simples. Définis dans `.zcode/agents/` de memscan (local, hors Git). Si ces deux
  types ne sont pas proposés à la reprise, utiliser `general-purpose` et écrire dans la
  consigne le modèle attendu.
- **DeepSeek travaille en parallèle** sur la synchronisation TAS de NiGHTS, dans l'arbre
  principal de m0boy (`targets/saturn/runtime/sh2.c`, `saturn_cd.c`…) et peut-être dans
  memscan (`SYNC.fr.md`). Conséquences :
  - ne rien éditer dans `/home/m/dev/m0boy` ni dans `/home/m/dev/memscan/build-nolto` ;
    tout le travail m0boy se fait dans un worktree sur une branche dédiée ;
  - la fusion dans `main` attend la fin de DeepSeek (ou le feu vert du propriétaire) ; elle
    se fait par rebase des branches, puis **nouvelles références d'état** (un changement de
    timing de DeepSeek change les dumps) ;
  - dans memscan, vérifier `git status` et n'ajouter que ses propres fichiers.
- **Marche observée depuis le 20 décembre au soir.**
  - Le plafond d'usage du plan GLM est une fenêtre de cinq heures : trois agents lourds en
    parallèle l'épuisent en une heure environ (coupures à 13h56, 15h13 et 20h30). Un agent
    coupé reprend par un message ; son travail en cours est sauvé en patch dans `reprise/wip/`
    avant toute reprise.
  - Un agent termine son paquet lui-même ; son contexte est compacté automatiquement par le
    harnais quand il se remplit. Pour qu'un paquet survive à son agent : un brief par paquet
    (`reprise/brief-*.md`), des règles communes (`reprise/brief-rules.md`) et un `CONTEXT.md`
    tenu à jour dans le répertoire de travail du paquet (`reprise/<paquet>/CONTEXT.md`) :
    fait, commandes, chiffres, échecs, reste à faire.
  - DeepSeek se pilote comme un ouvrier : `opencode run --auto` dans un worktree dédié, une
    petite tâche par appel (`reprise/ds.sh <nom> <répertoire> <modèle> "<tâche>"` garde
    l'identifiant de session et le journal). Seule la passerelle `opencode-go` a du solde
    (`opencode-go/deepseek-v4-pro`, `opencode-go/deepseek-v4.1-flash`) ; la clé directe
    `deepseek/*` répond « Insufficient Balance ». Aucune notification de fin : le journal et
    le `CONTEXT.md` font foi.
  - Worktrees (21 décembre) : m0boy `sh2` (P1, puis régions), `gpu` (P6), `m68k` (P5), `prov`
    (P8), `final` (P7), `dsp` (analyse du SCU DSP), `base` (8abee05 pristine, pour construire
    deepeel contre l'ancienne disposition) ; memscan `gpu`, `prov`, `dsp`.
  - Les arbres principaux bougent aussi par d'autres (commits d'horloge SH-2 et refonte HLE en
    cours dans m0boy `main`, comparaison de visites d'instructions dans memscan) : une fusion
    dans `master` attend que l'arbre principal soit calme sur les fichiers touchés.

## 1. État au 20 décembre 2026, 13h40

| chemin | branche | rôle | état |
|---|---|---|---|
| `/home/m/dev/memscan` | `master` | deepeel, docs | propre hors trois fichiers non suivis ; HEAD `6233975f` |
| `/home/m/dev/m0boy` | `main` | arbre principal, DeepSeek | HEAD `8abee05` ; `sh2.c` modifié non commité (`OPF_INTDIS`, `DP_IRQDBG`, délais LDC.L/STC.L) : **ne pas toucher** |
| `/home/m/dev/m0boy-wt/sh2` | `saturn-sh2-cores` | SH-2 : contextes dédiés, sites, régions | vierge à `8abee05` ; `build/bin/m0recomp` construit |
| `/home/m/dev/m0boy-wt/m68k` | `saturn-m68k-native` | 68000 son natif | sous-agent lancé à 13h25 ; patch attendu |
| `/home/m/dev/m0boy-wt/gpu` | `saturn-gpu-max` | GPU au maximum | sous-agent lancé à 13h25 ; patch attendu |
| `/home/m/dev/memscan/build-sh2` | — | deepeel avec `M0BOY_DIR=/home/m/dev/m0boy-wt/sh2` | construit à 13h43 ; sa capture `nochain-1500.dsy` sert de base |

**Travail local (hors Git)** : `/home/m/dev/memscan/output/nights/aot10/reprise/`

- `found-joue-2026-12-20.code` : copie de la couverture jouée par le propriétaire
  (`<CUE>-found.code`, 11 273 mots).
- `coverage-union.sh2` : campagne finale (11 097 mots) ∪ partie jouée → **11 681 mots,
  584 nouveaux**, format `deepeel-saturn-sh2-v1`.
- `build.sh <arbre> <sortie> [options m0recomp]` : génère et construit un lecteur depuis un
  arbre m0boy (générateur `<arbre>/build/bin/m0recomp` ou `build-nolto/bin/m0recomp`).
- `check.sh <lecteur> <dossier de références> [pas…]` : dump l'état dans les deux modes
  (`--interp`, natif) et les deux amorçages (BIOS réel, HLE) et compare aux références.
- `dsy.sh <deepeel> <sortie.dsy> <trames> [VAR=valeur…]` : rejeu du TAS 3810M avec capture
  DSY sans image (résolution TASVideos obligatoire, comme `run.sh`).
- `v2/` : lecteur construit depuis l'arbre principal à 13h26 (donc avec une partie du diff
  de DeepSeek). Références BIOS 60 M / 200 M / 600 M identiques interprété/natif.
  `bench/` (compteurs `perf`), `hle/` (captures).
- `v3-base/` : lecteur construit depuis le worktree `sh2` à `8abee05`.
  `ref/` : dumps `{bios,hle}-{interp,native}-{60000000,200000000,600000000}.state`.
  **Référence valable pour tout code qui part de `8abee05` et ne change pas le
  comportement** ; `ref/summary.txt` doit contenir six « interp == native ».
- `dsy-base/` : `nochain-1500.dsy` (interpréteur, 1 500 trames, 283,97 G instructions hôte),
  capté par `build-sh2/deepeel` à `8abee05` : identique à `aot10/batch/baseline.dsy` et à
  `aot10/ref.dsy` sur leur plage commune. **`aot10/ref.dsy` (10 000 trames, 253 Mo) reste
  donc la référence** pour tout code issu de `8abee05` sans changement de comportement.
  Inutile de recapturer 10 000 trames en interpréteur (disque).
- `perf/` : profil `perf` de l'ancien binaire, `icount.log` (instructions par trame).
- Livrables attendus des deux sous-agents : `m68k-native.patch` (+ `m68k-new/`),
  `gpu-max.patch` (+ `gpu-new/`) et leurs rapports.

**Mesures de base**

| mesure | valeur |
|---|---|
| ancien lecteur (spécialisation par mot, `aot10/native-2649463`), 300 M pas maître, BIOS, sans fenêtre | 13,0 s (trames 0 à 1160) |
| v2 (couverture union, LTO, `x86-64-v3`), 300 M pas | interprété ≈ 13,48 G instructions hôte ; natif par mot ≈ 12,89 G (−4,4 %) |
| instructions par trame (`DEEPEEL_SAT_ICOUNT`) | BIOS 0-483 : maître 220 K ; 483-700 : 66 K ; en jeu : maître 227-235 K, esclave 79-90 K, esclave actif |
| profil `perf` de l'ancien binaire | `chain` 24 %, `step_inner` 12 %, `native_sequential` 11 %, `saturn_devices_tick` 8 %, `cache_read` 5,5 %, `write_bus` 7 %, `read_bus` 4,5 %, `saturn_poke/peek` 3 %, `slave_catch_up_run` 4 %, `saturn_run` 3 %, `fetch` 2,6 %, 68000 3 % |
| démarrage HLE, sans aucun BIOS | logo Sega à la trame 265 (60 M), intro à la trame 1245 (300 M), image correcte |

Lecture : la spécialisation par mot ne touche que 11 % du profil ; plus de la moitié du
temps est dans la mécanique du pas (chaîne, pas simple, rattrapage de l'esclave avec ses
échanges de contexte, lecture), un cinquième dans les accès mémoire.

## 2. Décisions d'architecture

1. **Un cœur dédié par vrai CPU.** L'état porte `SaturnSh2 sh2[2]` (0 maître, 1 esclave) :
   contexte, bloc on-chip, interruptions en attente, phases de minuteries, échéances de bus
   (`ma_until`, `mm_until`, `write_finish`) et cache. `Saturn` pointe le côté qui exécute
   (`sh`) ; `state.in_slave` reste (observateurs de deepeel). Plus aucun échange de contexte.
   Le même code de région sert aux deux CPU, chacun avec son contexte.
2. **Régions par blocs depuis les sites.** Profil `deepeel-sh2-sites-v1` (PC, mot, coups).
   Chaque site est une entrée ; un bloc est une suite d'adresses consécutives ; le mot est
   revérifié à l'exécution (lecture à adresse constante) et tout écart rend la main au
   chemin générique avec le mot déjà lu. Les cibles connues s'enchaînent sans répartiteur.
3. **Même comptabilité du temps que le chemin chaîné** : `bus_fetch_wait`, `ma_until`,
   pipeline du multiplieur, `owed`/`deadline`, vidage à l'échéance, rattrapage de l'esclave
   après chaque pas du maître, conditions d'arrêt de `chain()`. Le rattrapage différé de
   l'esclave change l'ordre du bus : il n'est envisagé qu'au paquet P9, avec une preuve.
4. **Chaîne esclave** : l'esclave exécute les régions dans sa boucle de rattrapage, tick
   on-chip par instruction, arrêt sur vidage, changement de SR, arrêt, erreur d'adresse,
   observateur.
5. **Collecte de sites dans le runtime** : table (PC → mot, coups) tenue dans les lectures
   d'opcode des deux CPU, coût nul quand elle est absente ; l'hôte écrit `<CUE>-found.sites`
   (format v1) en fusionnant à la sauvegarde. Le générateur accepte sites v1 et listes de
   mots.
6. **Critère d'exactitude** : dumps d'état identiques (interprété/natif, BIOS/HLE) à
   60 M, 200 M et 600 M ; DSY identique sur 1 500 puis 10 000 trames entre interpréteur,
   chaîne et régions **dans le même binaire deepeel**, avec compteur de pas en région > 0.
7. **68000 son natif** par le profil Mega Drive/Néo Géo : fonctions page par PC, mot
   vérifié, mots d'extension vérifiés ou lus à l'exécution, repli interpréteur ; profil
   `deepeel-saturn-m68k-sites-v1` ; branchement par `MD_NATIVE_BUS_STEP`.
8. **GPU au maximum** : VDP1 et VDP2 en calcul Vulkan, parcours VDP1 conservé sur CPU pour
   le temps, le reste audité puis déplacé dès que sûr.
9. **LTO** (défaut du projet généré) et **PGO** (`SATURN_PBO`, `m0boy_pgo.cmake`),
    `x86-64-v3`.
10. **HLE par défaut** : sans `--bios`, le lecteur démarre en HLE (vérifié suffisant sur
    NiGHTS). Le binaire final se lance à côté du disque, seul.
11. **Fils d'exécution** : après tout le reste, optionnels, sans effet sur l'état émulé
    (présentation) ou en mode séparé documenté (esclave verrouillé par ligne).
12. **Format de dump figé** (13h50) : `SATURN_STATE_DUMP` écrivait la `SaturnState` brute
    (`saturn_host.c`), donc la moindre changement de disposition cassait la comparaison aux
    références. Le lecteur écrit désormais `SaturnStateDump`, la disposition de `8abee05`
    (8 497 928 octets), recopiée champ par champ. Les références `v3-base/ref` restent valables
    tant que le comportement matériel ne change pas, et le critère 6 cesse de dépendre de la
    disposition interne. deepeel compile contre les deux dispositions (`SATURN_HAS_SH2_CORES`).

## 3. Paquets de travail

| paquet | contenu | modèle | worktree / branche | dépend de |
|---|---|---|---|---|
| P0 | harnais et références | `flash` | `reprise/` | — |
| P1 | contexte dédié par SH-2 | `glm54` | `m0boy-wt/sh2` `saturn-sh2-cores` | P0 |
| P2 | collecte de sites SH-2 | `glm54` | idem | P1 |
| P3 | générateur de régions | `glm54` | idem | P2 |
| P4 | runtime des régions (maître, esclave) | `glm54` | idem | P3 |
| P5 | 68000 natif : intégration | `glm54` | idem (patch de `m68k`) | P2, patch m68k |
| P6 | GPU : intégration | `glm54` | idem (patch de `gpu`) | P2, patch gpu |
| P7 | lecteur final LTO + PGO + HLE | `flash` | idem puis `reprise/final/` | P1 à P6 |
| P8 | suivi matériel vers la carte | `glm54` | `m0boy-wt/prov` + memscan | P5 |
| P9 | fils d'exécution | `glm54` | `m0boy-wt/sh2` | P7 |
| P10 | docs, version, fusion | superviseur + `flash` | memscan, puis `main` | continu |

Un seul sous-agent à la fois sur le worktree `sh2` (mêmes fichiers). P5 et P6 s'intègrent
après P2 (conflits attendus dans `saturn.h`, `main.cpp`, `saturn_host.c`, `CMakeLists.txt`).

### P0 — Harnais et références (fait)

- `v3-base/ref` : six identités (`ref/summary.txt`). `dsy-base/nochain-1500.dsy` capté.
- 13h55 : `dsy-base/chain-1500.dsy` (chemin chaîné par défaut de deepeel, `build-sh2` à
  `8abee05`) est **identique** à `nochain-1500.dsy` : 283 970 286 227 contre 283 970 520 445
  instructions hôte, DSY égaux octet pour octet. Le chemin chaîné ne change ni l'état ni le
  coût : il appelle le même pas. Référence des régions (P4) : 1 500 trames dans `dsy-base/`,
  10 000 trames dans `aot10/ref.dsy`.
- Preuve : `v3-base/ref/summary.txt`, `cmp` des DSY, compteurs `perf`.

### P1 — Contexte dédié par SH-2

Refactorisation sans changement de comportement.

- `saturn.h` : `SaturnSh2 { SaturnCpu cpu; uint8_t onchip[0x200]; uint32_t irq_pending;
  uint8_t irq_hold; uint32_t wdt_acc, frt_acc; uint64_t ma_until, mm_until, write_finish;
  SaturnCache cache; }` ; `SaturnState` porte `sh2[2]` et perd `cpu`, `slave`, `onchip`,
  `irq_pending`, `irq_hold`, `wdt_acc`, `frt_acc`, `ma_until[2]`, `mm_until[2]`,
  `write_finish[2]`, `cache[2]` ; `Saturn` porte `SaturnSh2 *sh` ; `saturn_select(s, côté)`
  pose `sh` et `in_slave` ; plus de `swap_side`, plus de macro `saturn_onchip`.
- Correspondance : `s->state.cpu` → `s->sh->cpu` ; `s->state.{onchip,irq_pending,irq_hold,
  wdt_acc,frt_acc}` → `s->sh->…` ; `ma_until[cpu]` → `s->sh->ma_until` (idem `mm_until`,
  `write_finish`) ; `cache_side(s)` → `&s->sh->cache` ; `state.slave.X` →
  `state.sh2[1].X` **uniquement dans du code qui s'exécute côté maître** (relire chaque
  usage : les diagnostics des lignes 874-877 de `saturn_devices.c` servent aux deux côtés).
- Les hachages mémoire gardent l'adresse logique du bloc on-chip du maître.
- `saturn_reset` pose `sh = &sh2[0]` ; `flush_owed`, `slave_catch_up_run` et
  `saturn_slave_idle` sélectionnent le côté au lieu d'échanger.
- memscan : `src/mach/saturn_machine.c` (35 usages de `runtime.state.cpu`, `state.slave`,
  `state.onchip`, `in_slave`), la sauvegarde brute de `SaturnState` (lignes 128-162) et les
  caches de démarrage : **bump de la version de cache**, sinon un ancien cache serait relu
  avec la nouvelle disposition. Le code compile contre l'ancienne et la nouvelle disposition
  (`SATURN_HAS_SH2_CORES`), car `build-nolto` pointe encore sur l'arbre principal.
- Format de dump figé (décision 12) : `SaturnStateDump` + `saturn_state_dump()` dans le
  runtime ; sans lui, les douze références ne seraient plus comparables.
- Preuves, rejouées par le superviseur (`reprise/verify-p1.sh`, hors Git ; journaux
  `reprise/p1/verify.log` et `verify-old.log`) : `check.sh` → 12 « ok » ; `ctest -R "saturn|sh2"`
  de deepeel contre le worktree : même ensemble de réussites qu'avant (17 sur 29, les 12 échecs
  connus de la base) ; le même code deepeel, construit entièrement contre un runtime `8abee05`
  pristine (ancienne disposition, 579 cibles) : même liste de tests, même ensemble de réussites ;
  DSY 1 500 trames identique à la référence par le chemin chaîné et par l'interprété ;
  instructions hôte du rejeu (`perf stat -e instructions:u`) : 273 981 220 590 contre
  283 970 286 227 (−3,5 %).
- Fait : m0boy `18c715e` sur `saturn-sh2-cores` (poussé) ; memscan `ec76e97c` sur `master`
  (`src/mach/saturn_layout.h`, `saturn_machine.c`, dix-sept tests, `saturn_bios_probe`).

### P2 — Collecte de sites SH-2

- Runtime : table possédée par l'hôte, pointée par `Saturn`, tenue dans `fetch()` et dans la
  lecture chaînée de `step_body` (deux CPU, slots, BIOS, cartouche). Clé
  `((pc normalisé) << 16) | mot`, pc normalisé `(pc < 0x40000000 ? pc & 0x1fffffff : pc) & ~1`.
  Adressage ouvert, doublement à 50 %, drapeau d'erreur à un plafond ; coups saturants.
- Format `deepeel-sh2-sites-v1` : `cpu pc word slot hits` puis `end N` ; l'hôte écrit
  `0 pc word 0 hits`. Fusion à la sauvegarde : union des (pc, mot), coups = max ; réécrire
  sans nouvelle exécution laisse le fichier identique octet pour octet.
- Hôte : `<CUE>-found.sites` dans les mêmes conditions que `-found.code` ; `M0_SITES`
  choisit le chemin (vide : désactivé).
- Générateur (`recompiler/src/main.cpp`, section Saturn) : `--coverage` accepte les sites v1
  (plusieurs fichiers : union) et les listes de mots ; validation stricte.
- Preuves : dumps d'état identiques aux références avec la collecte active (60 M et 600 M,
  BIOS et HLE) ; le fichier produit est accepté par le générateur et contient tous les PC
  exécutés ; test CTest m0boy (variantes en un PC, croissance, fusion idempotente, queue).
- Commit, push.

### P3 — Générateur de régions

`recompiler/src/system/saturn/emitter.{h,cpp}` (à créer d'après
`output/nights/aot10/batch/regions-v2.patch` et `megadrive/emitter.cpp`). Entrée : sites
fusionnés + mots. Sortie : `runtime/saturn_regions.inc`, inclus par `sh2.c` sous
`SATURN_REGION_HEADER`, plus les tables de répartition.

- Bloc : suite d'adresses consécutives ayant un mot, coupée au premier changement de flot,
  au premier PC absent, à 64 instructions. Chaque site est une entrée (une IRQ, un
  `saturn_step` ou un chargement d'état peut reprendre partout).
- Répartiteur : PC normalisé → (bloc, index) par table directe de 256 entrées puis table
  par hachage parfaite ou recherche ; cible statique d'un bloc → appel queue direct.
- Par paliers, chacun validé : **A** opérations sur registres et BT/BF sans slot (élargi à
  tout le groupe 0-7, 4 et 6 sans mémoire, multipliations avec leur pipeline) ; **B**
  chargements et rangements (appel de `read_bus`/`write_bus` d'abord, puis chemin rapide
  WRAM en ligne sous conditions gardées) ; **C** flot avec slot (BT/S, BF/S, BRA, BSR, JMP,
  JSR, RTS, RTE, TRAPA).
- Les instructions hors régions restent couvertes par la spécialisation par mot puis par
  l'interpréteur.
- **Chiffrage du 20 décembre, 14h05** (profil `aot10/n.sites` du 11:07, TAS 3810M, découpé en
  blocs d'adresses consécutives coupés après un transfert de contrôle et son slot ;
  observations de l'outil) :

  | | maître | esclave |
  |---|---|---|
  | fetchs | 2 650 521 988 | 1 701 956 421 |
  | PC distincts / avec plusieurs mots | 76 613 / 2 669 | 2 402 / 0 |
  | part en WRAM haute | 99,2 % | 100 % |
  | fetchs en slot | 3,68 % | 13,81 % |
  | fetchs dans des blocs de ≥ 3 / ≥ 5 / ≥ 9 instructions | 93,6 % / 54,2 % / 42,1 % | 81,4 % / 76,4 % / 68,2 % |
  | part des 100 / 1 000 mots les plus fréquents | 59,7 % / 94,4 % | 71,6 % / 100 % |

  Mots dominants : maître `4011` (DT R0) 10,5 %, `89fc` (BT) 10,2 %, `c403` 10,0 % ; esclave
  `6020`, `2018`, `8dfc`, `7401` 10,5 % chacun (une boucle d'attente de quatre instructions,
  42 % des fetchs). `c403` est `MOV.B @(3,GBR),R0` (14h12 : relu dans le décodeur, la mention
  « opcode réservé » était fausse) : une lecture relative au GBR dans une boucle de
  scrutation, un seul PC pour 264 M coups, donc hors du palier A. **Méfiance** : 2 669 PC du
  maître portent plusieurs mots : ce profil ne garantit pas le mot réellement exécuté. Le
  générateur ne retient donc qu'un mot décodé par `saturn_decode`, un seul mot par PC, et la
  collecte de P2 (mot du fetch) prime sur ce profil.
- Preuves : test CTest m0boy (fixture synthétique : boucle en WRAM, reprise au milieu, mot
  réécrit, échéance, cache) ; le code généré se compile ; couverture annoncée vs atteinte.

### P4 — Runtime des régions

- `chain()` (maître) : répartiteur en tête de boucle, fonction de bloc, puis exactement les
  contrôles de `chain()` après chaque instruction (`slave_catch_up`, `flushes`, `deadline`,
  `closes_wait`, NMI, `irq_possible`). Comptabilité du temps identique à `step_body`
  chaîné (y compris `code_seen`, `dly_adjust`, multiplieur, interlock, `bus_halt`).
- Chaîne esclave dans `slave_catch_up_run` : régions tant que `slave_cycles < cible`,
  `saturn_devices_tick` par instruction, arrêts listés en décision 4.
- Repli : mot différent → `step_body(s, 0, 1, mot lu)` ; `--interp` et
  `DEEPEEL_SAT_NOREGIONS=1` neutralisent les régions ; compteurs par CPU
  (`SATURN_NATIVE_STATS`).
- Preuves par palier : `check.sh` 12 « ok » ; DSY 1 500 puis 10 000 trames identiques
  entre `nochain`, `chain` et régions, compteurs > 0 ; instructions hôte des 300 M pas et
  profil `perf` ; commit et push par palier.

### P5 — 68000 natif : intégration

Appliquer `m68k-native.patch` sur `saturn-sh2-cores` après P2, résoudre les conflits,
refaire toutes les preuves de son rapport (dumps 60 M / 200 M / 600 M natif = interpréteur,
`native_hits`), puis `check.sh` complet. Commit, push.

### P6 — GPU : intégration

Le GPU a commité `d421943` puis `05e725c` sur `saturn-gpu-max` (base `8abee05`, non poussé) :
mémoire hôte cachée sur iGPU, effacement VDP1 rejoué sur le GPU, slot GPU initialisé du
framebuffer, géométrie de compose issue de l'instantané VBlank-in ; puis l'effacement
automatique seul sur `SATURN_VDP1_ERASE` (`WRITE` reprend le sens « le tableau CPU prend la
main ») et un vrai bug de shader trouvé par le nouveau test (mot de remplissage écrit sans
l'échange d'octets). L'adaptation de deepeel est commitée dans `/home/m/dev/memscan-wt/gpu`
(`96c22d78`, base `a654854f`) : appel à cinq arguments, trois cas de régression ;
`test_saturn_vulkan` y passe entièrement. Preuves revérifiées par le superviseur : `fix-B` ==
`fix-C`, `fix-A` n'en diffère que par `vdp1_gpu`, et `fix-A`/`fix-B` sont identiques aux
exécutions du superviseur avec `d421943` (les chemins corrigés ne sont pas atteints par NiGHTS
en 1 500 trames).

Fait (21 décembre, 2h) : `saturn-gpu-max` rebasé sur P1 (`8d1fc5a`, `9a33a15`, plus `5704a14` :
le dump de la fenêtre passe par `saturn_state_dump()`), poussé. Preuves rejouées par le
superviseur (`reprise/verify-p6.sh`, journal `reprise/p6.log`) : 12 « ok » ; les trois chemins
vidéo de 1 500 trames redonnent `fix-A/B/C` octet pour octet ; deepeel construit contre cette
branche : 11 échecs sur 29, les 12 connus moins `saturn_vulkan`. Côté memscan, la branche
`saturn-gpu-max` (`d846f304`) est rebasée sur `master` et poussée ; sa fusion dans `master`
attend que l'arbre principal soit calme (`saturn_machine.c` et `test_saturn_vulkan.c` y
portent le travail non commité d'un autre).

### P7 — Lecteur final

Branche de fusion `saturn-native` (sh2 + m68k + gpu). Construction avec `SATURN_LTO=ON`,
`M0BOY_ARCH` en `x86-64-v3`, puis PGO en une commande :
`cmake "-DTRAIN=saturn_host;<CUE>;--mute;--steps;150000000" -DTARGET=saturn_host -P gen/m0boy_pgo.cmake`.
Vérifier `-fprofile-use` dans `build.ninja`. Livrer `saturn_host` et `jouer.sh` dans
`reprise/final/`, lançables à côté du disque sans BIOS. Mesures : médiane de cinq runs sans
fenêtre (300 M pas), trames par seconde en fenêtre avec `DEEPEEL_NO_PACE=1`. Doc
`NATIF.fr.md`.

### P8 — Suivi matériel vers la carte

Prolonger [la contribution du matériel](README.fr.md#contribution-du-matériel-à-la-carte) :
lectures VDP2 (tables de noms, motifs, CRAM) au rendu, lectures et fetch du 68000, échantillons
SCSP, mots de commande et textures VDP1 ; provenance propre de la RAM son, de la VRAM VDP2
et de la CRAM dans `src/mach/saturn_machine.c` ; les écritures SH-2 vers la RAM son
propagent l'origine. Preuves : `test_core`, `test_coverage`, une courte campagne créditant
ces octets ; doc `README.fr.md`.

### P9 — Fils d'exécution (optionnel, après P7)

D'abord la présentation (double tampon de l'instantané VBlank, fil séparé) : l'état émulé
doit rester identique. Ensuite seulement l'esclave sur son propre fil, verrouillé par
ligne, en mode séparé documenté comme non déterministe ; l'abandonner si le gain mesuré
est inférieur au risque.

### P10 — Docs, version, fusion

`RECOMPILATION.fr.md` (état réel des lots), `NATIF.fr.md` (HLE par défaut, collecte des
sites, PGO), `AVANCEMENT.fr.md` (journal), `README.fr.md`, `PERF.fr.md` de m0boy,
`GB-HISTORIQUE.fr.md` ; incrément de la version dans `CMakeLists.txt` au premier changement
visible. Après DeepSeek : rebase des branches sur `main`, nouvelles références, fusion,
push.

## 4. Procédures

```bash
R=/home/m/dev/memscan/output/nights/aot10/reprise
# construire un lecteur depuis le worktree sh2 (couverture union)
$R/build.sh /home/m/dev/m0boy-wt/sh2 $R/v4 --coverage $R/coverage-union.sh2
# exactitude : 12 comparaisons aux références de v3-base
$R/check.sh $R/v4/build/saturn_host $R/v3-base/ref
# instructions hôte (nom de l'événement en champ 3, valeur en champ 4)
perf stat -e instructions:u -x, -o stat.txt $R/v4/build/saturn_host "$CUE" --mute --steps 300000000
# deepeel contre le worktree, puis DSY
cmake -S /home/m/dev/memscan -B /home/m/dev/memscan/build-sh2 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DM0BOY_DIR=/home/m/dev/m0boy-wt/sh2 -DDP_SAT_COMPAT=none && ninja -C /home/m/dev/memscan/build-sh2 deepeel
$R/dsy.sh /home/m/dev/memscan/build-sh2/deepeel $R/dsy-base/regions-1500.dsy 1500
cmp $R/dsy-base/nochain-1500.dsy $R/dsy-base/regions-1500.dsy
```

Disque : `/home` compte 5 Go libres ; détruire les projets et captures qui ne servent plus.
Deux benchmarks ne se chevauchent jamais. Les dumps d'état font 8,5 Mo chacun.

## 5. Faits de code à ne pas redécouvrir

- `sh2.c` : `step_body(s, alternate, chained)` (prologue complet ou pas chaîné), `chain()`
  (arrêt sur `flushes`, `!deadline`, `closes_wait`, NMI, `irq_possible`), `chainable()`,
  `idle()`/`wait_loop()` (boucles d'attente élidées), `slave_catch_up_run` (esclave par pas
  simples, `slave_skip_wait`), `saturn_run`. Spécialisation par mot : `native_sequential`
  sous `SATURN_NATIVE_HEADER`.
- Modèle de temps : bus partagé `bus_until`, `ma_until` par CPU (attendu par le prochain
  fetch de PC pair), `mm_until` (multiplieur), `write_finish`, cache SH7604 4 voies
  (lecture en cache-through payant son temps de bus), lot `owed`/`deadline` avec vidage.
- Écrire hors WRAM synchronise d'abord les périphériques (`bus_sync` → `time_sync` →
  `flush_owed`), ce qui termine la chaîne : après un pas sans vidage, seule une baisse du
  masque SR peut rendre une IRQ acceptable (approximation déjà présente dans `saturn_run`,
  que ne connaît pas le rejeu deepeel, pas par pas).
- Format sites v1 : lignes `cpu pc word slot hits` (hex, hex 8, hex 4, décimal, décimal),
  queue `end N`. Existant : `aot10/n.sites` (81 812 lignes).
- Prototype validé de la session précédente : `aot10/batch/regions-v2.patch` (256 PC du
  maître, registres seuls, dans `chain()` ; DSY 10 000 trames identique à son époque ;
  −4,5 % d'instructions sur 1 500 trames).
- 68000 son : cœur Mega Drive en `MD_EXT_BUS` (`saturn_m68k.c` + `md_full_cpu.c`, noms
  renommés `sat68k_*`) ; `md_full_ext_run` fait un pas interprété par instruction ; crochet
  `MD_NATIVE_BUS_STEP` disponible ; chaque mot d'extension lu paie `ext_rd_wait` (2).
- Vulkan : `targets/saturn/video/` (`saturn_vulkan.c`, `saturn_present.c`, calculs
  `vdp1.comp`, `vdp2.comp`, `capture.comp`) ; crochets `draw_vdp1`, `access_vdp1`.
- Suivi matériel : `SATURN_DEVICE_READ` émis par DMA SCU indirect, DSP, en-tête de commande
  VDP1 ; consommé dans `bus_access` (`saturn_machine.c`).
- deepeel sauvegarde l'état Saturn brut (`memcpy` de `SaturnState`) : tout changement de
  disposition exige un bump de version des caches.
- deepeel utilise déjà `saturn_replay_batch` quand m0boy définit `SATURN_HAS_REPLAY_BATCH`
  (`saturn_machine.c`, lignes 1265 et 1696) : c'est par cette entrée que les régions seront
  validées en rejeu DSY. Le patch du prototype (`aot10/batch/regions-v2.patch`) la définit.

## 6. Critères de fin

1. Lecteur natif construit depuis la branche fusionnée, LTO + PGO, lancé à côté du disque
   sans BIOS, NiGHTS jouable en Vulkan.
2. Les deux SH-2 et le 68000 s'exécutent en code natif pour la part mesurée (compteurs
   publiés), état identique à l'interpréteur sur 60 M / 200 M / 600 M pas et DSY identique
   sur 10 000 trames.
3. Part native et gain mesurés (instructions hôte, temps), profil `perf` joint.
4. Carte : les consommateurs matériels créditent leur provenance.
5. Docs à jour, version incrémentée, branches fusionnées et poussées.

## 7. Journal d'avancement

- 13h20 : état des lieux, mesures de base, profil.
- 13h27 : couverture jouée fusionnée (11 681 mots), lecteur v2, références 60 M / 200 M /
  600 M identiques interprété/natif.
- 13h31 : HLE vérifié suffisant (logo, intro, image correcte).
- 13h25 : sous-agents 68000 et GPU lancés dans leurs worktrees.
- 13h35 : worktree `sh2` créé ; 13h38 : références `v3-base` (six identités) ; 13h43 :
  deepeel `build-sh2` construit, `nochain-1500.dsy` identique à l'ancienne référence.
- 13h45 : plan écrit et poussé (memscan `master`). Rien de commité dans m0boy : P1 commence.
- 13h50 : reprise. Les deux sous-agents (68000, GPU) tournent encore, aucun patch livré.
  Constat : le dump d'état était la structure brute → décision 12 (format de dump figé).
  P1 lancé (`glm54`, worktree `sh2`) ; sa base de tests et ses mesures sont relevées avant
  toute modification ; ses preuves vont dans `reprise/p1/`. Capture `chain-1500.dsy` lancée
  en parallèle (chemin chaîné de `build-sh2` à `8abee05`, à comparer à `nochain-1500.dsy`).
- 13h56 : le plafond d'usage du plan (`GLM-5.4`) est atteint avec trois agents en parallèle.
  Le 68000 s'arrête en plein émetteur (5 fichiers modifiés, 4 nouveaux, dans son worktree),
  le GPU sur son audit, P1 n'avait rien écrit. Sauvegarde locale : `reprise/wip/`.
  13h58 : plafond réinitialisé par le propriétaire, les trois agents reprennent.
  Constat : les tests Saturn et SH-2 sont ceux de deepeel (28 dans `build-sh2`, motif
  `saturn|sh2`), le build d'un worktree m0boy n'en déclare aucun (`BUILD_TESTS` à OFF).
- 14h04 : P1 relevé sa base de tests (`reprise/p1/ctest-before.log`). À 14h12, le 68000 et le
  GPU ont avancé dans leurs worktrees (127 et 253 lignes ajoutées), P1 n'a encore rien écrit.
  Correction : `c403` est `MOV.B @(3,GBR),R0`, non un opcode réservé. Brief du paquet « régions
  palier A » (P3 et P4 maître ensemble, un seul agent) rédigé hors Git
  (`output/nights/aot10/reprise/brief-regions.md`), à lancer dès que P1 est commité. Chemin
  chaud relu pour le rédiger : `step_body` chaîné (fetch, `bus_fetch_wait`, interlock,
  spécialisation par mot, puis `owed`/`deadline`), arrêts de `chain()`, rattrapage de l'esclave
  après chaque pas du maître.
- 14h33 : P1 passe ses 12 états de référence (BIOS et HLE, natif et interprété, 60 M, 200 M,
  600 M) ; le dump figé est vérifié identique à `8abee05` champ par champ (232 champs,
  8 497 928 octets). Correction : la base de tests Saturn et SH-2 de deepeel compte 12 échecs
  sur 29 (`saturn_bus`, `saturn_native`, `saturn_vulkan`, `saturn_cd` et consorts), pas neuf.
- 14h45 : brief du paquet P8 rédigé hors Git (`reprise/brief-provenance.md`). Constats : le 68000
  et le SCSP lisent la RAM son hors bus observé (`bus_read`, `mix_pcm` — seulement s'il y a une
  sortie audio), le rendu Vulkan ne lit rien en C, les DMA SCU depuis le tampon CD portent déjà
  une origine disque (`SATURN_DISC_WINDOW`). Décision : une marque « lu depuis la dernière
  écriture » par octet de RAM son, VRAM VDP2 et CRAM, tenue par le runtime, sans coût sans
  observateur ; passe VDP2 logicielle une fois par trame. Lancement après P1 et le 68000.
- 14h58 : le GPU livre `d421943` sur `saturn-gpu-max` (base `8abee05`, non poussé) : mémoire
  hôte cachée sur iGPU, effacement VDP1 rejoué sur le GPU, slot GPU initialisé du framebuffer,
  géométrie de compose issue de l'instantané VBlank-in. Preuve reproduite par le superviseur :
  deux exécutions fenêtrées de 1 500 trames (Vulkan complet, rendu logiciel) redonnent les
  dumps de l'agent octet pour octet ; les trois chemins vidéo ne diffèrent que par `vdp1_gpu`
  (un octet), contre 207 488 octets avant.
- 15h05 : relecture du GPU. Défaut latent : le crochet `SATURN_VDP1_WRITE` sert aussi aux
  écritures du bus dans le framebuffer et aux listes refusées par le GPU ; le nouveau traitant
  les prenait toutes pour l'effacement automatique et gardait le slot GPU autoritaire. NiGHTS
  ne l'atteint pas en 1 500 trames (663 crochets, 657 effacements rejoués). Correctif demandé :
  un accès `SATURN_VDP1_ERASE` distinct, `WRITE` reprend le sens « le tableau CPU prend la
  main », plus l'adaptation de deepeel (signature à cinq arguments, test) dans un worktree
  memscan séparé (`/home/m/dev/memscan-wt/gpu`). P1 : capture DSY de 1 500 trames identique à
  la référence (`DEEPEEL_SAT_NOCHAIN=1`) d'après son journal ; `core_unbounded` est sensible à
  la charge de la machine (cinq reprises seules : trois succès, deux échecs à charge 10).
- 15h13 : le plafond d'usage est atteint une seconde fois (fenêtre de cinq heures, réinitialisé à
  19h37) : les trois agents sont coupés. Sauvegarde de tout travail en cours dans
  `reprise/wip/1500-quota/` (patchs du 68000, de P1 et du GPU). À 19h53, sur « continue » : P1
  repris en main par le superviseur ; le 68000 et le GPU relancés à 19h58 avec consigne
  d'économie de quota.
- 19h55–20h03 : rejeu indépendant de P1 : 12 « ok », même ensemble de réussites deepeel (17 sur
  29), DSY 1 500 trames identiques aux références (chaîné et interprété), 273 981 220 590
  instructions hôte contre 283 970 286 227 (−3,5 %). Le contrôle « ancienne disposition » du
  script était faux (il ne construisait que `deepeel` : exécutables de test et fixtures absents,
  28 échecs artefacts) ; corrigé, tout se construit contre un runtime `8abee05` pristine et la
  suite donne le même ensemble (20h11).
- 20h03 : le GPU livre `05e725c` et l'adaptation deepeel (`96c22d78`) : `test_saturn_vulkan`
  entièrement vert dans son worktree ; dumps `reprise/gpu/dumps/fix-A/B/C.bin` revérifiés par le
  superviseur (B == C, A = B + `vdp1_gpu`, identiques à ses exécutions avec `d421943`).
- 20h07 : P1 commité dans m0boy (`18c715e` sur `saturn-sh2-cores`, poussé) ; 20h11 : côté
  deepeel (`ec76e97c` sur `master`). Les régions palier A sont lancées (`glm54`, branche
  `saturn-regions` depuis `18c715e`, worktree `sh2`).
- 20h10 : DeepSeek par OpenCode : la mécanique marche (session neuve depuis un répertoire donné,
  flux d'événements JSON, `--auto`), mais les cinq routes vers ses modèles répondent « Insufficient
  Balance » (HTTP 402). Rien ne lui est confié tant que le compte n'est pas rechargé ; les briefs
  restent prêts (`reprise/brief-provenance.md`, puis P2 et l'intégration P6).
- 20h23 : P6 rejoué sur P1 (`reprise/p6.log`) : 12 « ok », trois chemins vidéo identiques à
  `fix-A/B/C`, deepeel 11 échecs connus.
- 20h30 : troisième coupure du plafond d'usage (réinitialisé à 0h53) : les régions n'avaient rien
  écrit ; le 68000 était en plein diagnostic (SCIPD/SCIEB, compteur d'un gestionnaire dans le dump
  final). Travail du 68000 sauvé dans `reprise/wip/0213-quota/`.
- 21h30 : les arbres principaux bougent (autres) : m0boy `main` `b22d6a8` et `d3db72f`
  (échantillonnage des interruptions SH-2, entrée d'exception, fin de lecture CD) et une refonte
  HLE non commitée (`saturn_bios_hle.c` découpé en `saturn_hle_*.c`) ; memscan `master` `789b8b31`
  (comparaison de visites d'instructions) et des tests SCSP non commités.
- 2h13 (21 décembre) : DeepSeek répond par `opencode-go` (compte rechargé ; la clé directe reste à
  solde nul). Briefs écrits : règles communes, P7 (lecteur final LTO + PGO), P2 (collecte de
  sites), analyse du SCU DSP ; P8 mis à jour. Trois sessions DeepSeek lancées en petites tâches :
  P8 tâche 1 (runtime, `deepseek-v4-pro`), P7 tâche 1 (mesures, flash), analyse SCU DSP tâche 1
  (flash). P6 poussé (m0boy et memscan). Sur consigne du propriétaire, les anciens agents
  terminent leur paquet : le 68000 reprend jusqu'au bout, rebasage sur P1 compris ; le générateur
  de régions (P3 seul) est relancé sur un agent neuf avec `reprise/p4/CONTEXT.md`.
- 2h45 (21 décembre) : **arrêt** sur ordre du propriétaire : cinq workers simultanés (trois sessions
  DeepSeek, deux agents GLM) ont saturé la machine (RAM, tmpfs ; un Codex voisin tué pendant la
  saturation) et épuisé les plafonds d'usage. Tout est arrêté, aucun agent de plus. État détaillé de
  chaque paquet : `reprise/stop/ETAT.md` ; travail non commité sauvé en patchs dans `reprise/stop/`.
  - P7 : mesures HLE 200 M de pas, (a) sans LTO 126 765 943 540 et (b) LTO 122 891 596 349
    `instructions:u` (−3,06 %), dumps identiques à la référence ; PGO non mesuré. Découvertes : le
    projet généré a sa propre option `SATURN_LTO` (un `-flto` littéral : `M0BOY_LTO=OFF` ne suffit
    pas) ; `DEEPEEL_SATURN_MAX_FRAMES` n'existe pas à `18c715e`.
  - P8 : rien écrit. Analyse SCU DSP : compteurs instrumentés, aucune mesure. Régions : rien codé,
    notes dans `reprise/p4/CONTEXT.md`. 68000 : travail complet non commité, intact.
  - Règle pour la suite : deux workers au maximum à la fois, builds avec `TMPDIR` hors du tmpfs.
- 14h (21 décembre) : **P1 et P6 mainlinés** sur les nouveaux `main` (m0boy `a72ec6a`, memscan
  `2b6ce238`, corrections vidéo de GPT conservées ; un alias DIVU perdu au rebasage a été repris :
  `$FFFFFF20-$FFFFFF3F` relit le banc de registres, vu par le test `saturn_cache`). Mise en page
  d'échange = `SaturnState` de main, **8 499 648 octets**, écrite champ par champ. Preuve : 12 états
  identiques à main (`reprise/p10/run1.log`). Campagne de couverture en direct lancée puis arrêtée
  sur ordre (~6 trames/s pendant mes builds concurrents).
  - **Rejeu natif du TAS** : `saturn_host IMAGE --pads F` (ou `M0_PADS`) rejoue une chronologie
    manette, 8 octets par trame (masque 16 bits puis X, Y, R, L), en headless ; `tools/saturnpads`
    (C) l'écrit depuis un film par le chargeur du rejeu, après résolution TASVideos. 3810M : 6 000
    trames sans faute, HLE en 87 s, BIOS réel en 109 s. **Synchro avec le film non prouvée** (aucun
    état de référence deepeel obtenu : le rejeu seul s'interrompt à la trame 26 avec les options
    d'observation).
  - **Coût par instruction mesuré** (1 500 trames, 302 M de pas, TAS, HLE) : 707 instructions hôte
    par pas SH-2, 141 branchements. Répartition : `saturn_devices_tick` 25 % (son 10 %),
    boucle `chain` 19 %, rattrapage esclave 7,4 %, code « natif » 7 % (`native_sequential` n'est
    qu'un dispatch vers l'interpréteur `sequential()` : **rien n'est recompilé à ce stade**),
    `cycles_to_event` 4,7 %. LTO puis PGO ne peuvent rien sur cette structure.
  - Deux causes trouvées et corrigées (état final identique, 12 états ok ; 213,6 → 194,4 G
    d'instructions, −9 %) : (1) `saturn_cd_deadline` comparait l'accumulateur de streaming à la
    période d'un secteur de données alors que NiGHTS streame des secteurs **audio** (période double) :
    une échéance de 1 cycle pendant toute la seconde moitié de chaque période, soit 22,07 M vidages
    à un cycle d'intervalle (sur 65,7 M échéances calculées) ; garde-avance rapide du CD alignée ;
    (2) le son coupe le 68000 en tranches de 64 cycles (une échéance toutes les ~152 cycles
    maître, 24,4 M vidages) : taille déplaçable par `SATURN_SND_SLICE` (défaut inchangé, 64 ;
    1024 : −4 %, hash différent, donc risque pour la synchro TAS — à décider).
  - Il reste ~43 M de vidages pour 302 M de pas : ils ne viennent plus des échéances mais des
    accès aux registres (chaque accès vid le temps accumulé : tick + recalcul d'échéance, ~700
    instructions hôte). C'est la cible de P2 : exécuter par blocs et ne synchroniser les
    périphériques qu'aux points qui l'exigent. Diagnostic permanent :
    `SATURN_DEADLINE_STATS=1` (source et taille de chaque échéance).
  - Mainliné : m0boy `origin/main` = `96c3ecb` (générateur, `--pads`, CD), deepeel `tools/saturnpads` = `f8c68673`.
  - Le générateur n'appliquait pas LTO/PGO aux projets Saturn : `add_optimise` cherchait le nom
    du fichier dans le texte, et mon commentaire CMake le citait ; il cherche maintenant la ligne
    `include(`.

### 17h (21 décembre) — Exécution par blocs (P2, coût par instruction)

- **Ce qui est fait** (m0boy `81dbafa`) : `chain()` exécute en un bloc (`blk_run`, `sh2.c`) les
  instructions consécutives du maître sur registres, WRAM et décalages, plus `BT`, avec la
  comptabilité d'un pas chaîné chacune (attente de fetch, modèle de cache Saturnus, états dus,
  vidage à l'échéance). Tout le reste (autre branchement, accès hors WRAM, accès non aligné,
  services HLE) arrête le bloc avant l'instruction et passe au pas chaîné d'origine.
  `DEEPEEL_SAT_NOBLOCK=1` désactive le bloc.
- **Exactitude** : 12 états de référence identiques (BIOS/HLE, interprété/natif, 60 M, 200 M,
  600 M), hash identique sur 1 500 trames du TAS 3810M en HLE (`2632de97…`) et avec le vrai BIOS
  (`786f12d1…`), tests deepeel Saturn/SH-2 31/32 (seul `sh2_timing`, rouge aussi sur master).
- **Gain observé** (même binaire, 1 500 trames, HLE) : 213,2 → 202,4 G d'instructions hôte,
  **−5 %** ; 147,6 M des 302 M de pas passent en bloc. Ce n'est pas la réduction drastique
  visée : la mécanique du pas n'est pas le gros du coût.
- **Où va le temps** (profil du même passage) : ticks de périphériques ≈ 25 % (`saturn_devices_tick`
  13 %, son 6,5 %, `cycles_to_event` 3 %), rattrapage de l'esclave endormi 7,7 % (il n'exécute
  **aucune** instruction dans ce replay : `slave_wait`), mécanique ≈ 65 % (`blk_run` 11 %,
  `step_inner` 11 %, `chain` 8,6 %, `saturn_run` 5,4 %, `sequential` 4,8 %, bus et cache 12 %).
- **Comptage des vidages** (47,5 M pour 1 500 trames, un tous les 15 cycles) : 20,8 M viennent
  d'un accès hors WRAM (`time_sync` : vidage du temps accumulé, puis l'instruction règle ses
  propres cycles par un second tick), 26,3 M de l'échéance. Les accès hors WRAM sont à 76 %
  (15,8 M) des **écritures de 0x80 dans FTCSR** à deux sites (`0x0602f24e`, `0x0601f176`) : une
  boucle d'attente qui efface le drapeau à chaque tour. `idle_ticked` n'y est pour rien
  (487 k appels).
- **Essais non conservés** : (1) après une synchronisation, garder l'échéance au lieu de
  l'annuler (la chaîne continue) : −7 % mais hash différent, donc le découpage des ticks n'est
  pas neutre pour un périphérique ; (2) variante exacte (l'instruction règle ses cycles
  directement, mêmes instants de tick, hash identique) : aucun gain — le prix est le nombre de
  ticks, pas la reprise de chaîne ; (3) rattrapage différé de l'esclave endormi : ses minuteries
  tournent, condition jamais vraie.
- **Faits de code** : dans ce cœur, `BF` (0x8d) est décodé **avec** slot (`(key & 4)`), seul `BT`
  (0x89) est sans slot ; le groupe 5 est exécuté par `sequential()` comme `MOV.L @(4×d,Rm),Rn`
  pour tout le groupe (LDS/STS compris) ; un bloc terminé par un vidage doit compter son
  dernière instruction (deux bugs corrigés ici, tous deux vus comme une IRQ prise une
  instruction trop tard).
- **Leviers suivants, par potentiel mesuré** : sauts de boucle FTCSR (≈ 10 %) ; alléger le tick
  (cinq `vdp2reg_set` et deux `line_of` par appel) ; puis seulement la mécanique (cœur maigre ou
  régions P3/P4). Aucun ne donne à lui seul la réduction drastique.

### 18h (21 décembre) — Boucles d'attente : où part le temps (mesures, rien d'acquis)

But : réduire le nombre d'instructions hôte par instruction émulée au-delà des −5 % du bloc exact.
Résultat net de l'heure : **aucun gain validé** (202,4 G d'instructions hôte sur les 1500 trames TAS, inchangé).
Ce qui suit est un relevé, à ne pas refaire.

**Ce que le TAS exécute.** 302 M de pas, 47,5 M de vidanges (`flushes`). Les vidanges ne viennent pas
de la boucle FTCSR seule : la source dominante des échéances est la **tranche son** (le 68000 tourne par
tranches de 64 cycles son, `SATURN_SND_SLICE`, soit ≈140 cycles SH-2). Le libellé `SCU DSP/CD` de
`SATURN_DEADLINE_STATS` est faux pour l'indice 4 : c'est `sound` (24,4 M d'échéances de 65 à 512 cycles).
Le SCU DSP ne tourne jamais dans ce replay (0 pas).

**La « boucle FTCSR » n'est pas une boucle.** Les deux sites (`0x0601f172`, `0x0602f24a`) sont une
fonction de cinq instructions : `MOV.B R0,@(0x10,GBR)` (drapeau en RAM de travail à `GBR+0x10`,
`GBR = 0x060ffc00`, pas WTCSR), `BT +2`, `MOV.B @R2,R0` (FTCSR, `R2 = 0xFFFFFE11`), `TST R0,R1`
(`R1 = 0x80`), `BT -6`, puis `RTS`. Elle lit au plus une fois ou deux et revient : les 15,9 M de lectures
sont des appels répétés par les boucles clientes. `idle()` y entre 15,9 M de fois et la rejette à raison.

**Têtes de boucles vues par `idle()`** (entrées) : `0600dbb4` 1,6 M (2 instructions : store GBR, `BF -3`),
`060062b2` 1,15 M (groupe 7 : `MOV.L @R15+,R7`…), `06006c9e4` 394 k, `06004024` 144 k, et ≈2,3 M
d'entrées de sondages de registres qui ne sont ni TVSTAT ni FTCSR (rejet ligne « TVSTAT » de
`wait_loop`). 480 k d'entrées de sondages TVSTAT sont sautées (tour de 5–6 cycles).

**Essais écartés, tous vérifiés par hachage (`2632de972fb16fb8` HLE, `786f12d10c6bab88` BIOS).**
- *Tours à bas prix* : tours exécutés par `step_inner` sans synchronisation des accès FTCSR/RAM de
  travail, vidange avant l'instruction qui franchirait l'échéance. Exact (hachage identique), mais
  zéro gain : les tours font 2 à 6 cycles et l'échéance son tombe tous les ≈140 cycles.
- *Tours passés par `saturn_run` lui-même* (chaînage identique au cas sans reconnaissance, recherche de
  boucle imbriquée interdite) : exact seul, aucun gain. Garde : `irq_pipe` n'est mis à jour que par le pas
  non chaîné, un tour joué par `saturn_step` n'est pas le tour chaîné.
- *Store GBR vers la RAM de travail accepté dans `wait_loop`* (groupe 4, `0x43xx`, Rn ignoré par le
  matériel, déplacement = octet bas) : −29 M de pas, **hachage différent** (`a8b31f8c…`, 4805 IRQ au lieu
  de 5225), avec ou sans le point précédent. Cause non trouvée. Rustine conservée hors Git
  (`reprise/p10/wait-explore.patch`).
- Fausse piste : `MOV.B R0,@(0x10,GBR)` pris pour une écriture de WTCSR (GBR vaut `0x060ffc00`).

**Fait d'analyseur** : dans `wait_loop`, un `BT`/`BF` ( `0x89xx`/`0x8bxx`) situé avant la branche de fermeture
était décodé comme `TST #imm,R0` (cas 0x8, `n == 8`) ; inatteignable tant que le balayage s'arrête au
premier `0x89`/`0x8b`. Non corrigé (sans effet mesuré).

**Levier restant, par ordre de coût** : les vidanges elles-mêmes (≈20 % : `saturn_devices_tick` 13 %,
`snd_tick` 6,5 % — cinq `vdp2reg_set` et deux `line_of` par appel), puis le cœur (≈42 %), puis les
boucles de deux instructions `store GBR ; BF` dont le saut exact reste à démontrer (≈10 % des pas).

### 19h (21 décembre) — Le coût par pas : −7,3 % (m0boy, hachages identiques)

Reprise des deux leviers de 18h. Mesure : `perf stat -e instructions:u` sur les 1500 trames TAS, lecteur HLE,
**202,43 G → 187,69 G (−7,3 %)** ; BIOS 221,9 G → 221,6 G (−0,3 %). Contrôles : les 12 états de
`check.sh` identiques, hachages TAS `2632de972fb16fb8` (HLE) et `786f12d10c6bab88` (BIOS), et trace
différente­lle des 5225 interruptions prise (cycle, source, vecteur, PC) identique trame par trame.

**La « boucle store GBR » de 18h était `DT R7 ; BF -3`.** `0x4710` est `DT Rn` (R7 − 1, T = R7 nul), pas
`MOV.L R0,@(disp,GBR)` : une temporisation comptée (≈773 000 tours au 28ᵉ trame, 4 cycles le tour). Le saut
de 18h sautait le temps sans décrémenter R7, d'où la sortie fausse et, plus loin, les interruptions perdues :
c'est retrouvé à la trace (premier écart à la trame 35, avant toute interruption). `wait_loop` décode
maintenant `DT` ; le corps compte (`WAIT_COUNT`, registre en bits 12–15) sauf si une autre instruction du
corps réécrit ce registre (sondage `MOV.B @(4,GBR),R0 ; DT R0 ; BT -4` : R0 est rechargé, le `DT` ne fait
que tester). Le grand tick est borné par les tours qui restent au registre, le registre est décrémenté d'autant,
le dernier tour reste réel. Gain seul : −0,5 % (les temporisations sont courtes) ; conservé parce qu'exact
et parce qu'il ferme une fausse piste.

**Les vidanges, ventilation par symboles inline** (build `RelWithDebInfo`, même code) : la vidange hors son
ne pèse que ≈3,5 % (`saturn_devices_tick` propre) + 3 % (`cycles_to_event`) ; le son est du vrai travail
(`dsp_run_sample` 6,8 % — 128 pas de DSP SCSP par échantillon, 44,3 k échantillons ; 68000 2,9 %).

- *Chemin rapide de l'esclave* (`saturn_slave_wait_step`, `saturn_devices.h`) : après chaque pas maître,
  quand l'esclave est garé ou arrêté et a moins de 64 K cycles de retard, ses deux minuteries avancent sans
  le sélectionner (pas de `saturn_select` aller-retour, pas de tick). **−5,2 %**, puis −0,5 % de plus en
  l'inlinant (`frt_tick`/`wdt_tick` déplacés dans l'en-tête).
- *Mixage HLE sous garde* (`saturn_hle_sound_mix`) : appelé par chaque vidange, il ne relit que 68 octets de
  la RAM son (`$B120..$B153`, `$780..$78F`) ; mêmes octets et aucune voix dont la note arrive ou dont la
  tonalité suit l'âge de la note (PEG, PLFO) → il réécrirait les mêmes emplacements, il retourne.
  **−1,0 %** seulement : la plupart des voix ont un PEG/PLFO, la garde saute rarement.
- Écartés : DSP pré-décodé (≈40 instructions sur ≈330 par pas, <1 % pour un gros changement), borne « calme »
  du CD (il faudrait revalider chaque écriture de `saturn_cd.c`).

**Artefact de relevé, pas un écart** : aux trames 422–424 le hachage mémoire à la frontière diffère et l'horloge
y est 108 cycles plus tard ; à la vidange près, les deux modes posent la frontière au même instant (+2 cycles,
le dépassement propre au mode bloc : `owed >= deadline` après une instruction entière).

**Diagnostic ajouté** : `SATURN_FRAMEHASH=1` écrit sur stderr chaque front de trame (`fh`, horloge, hachage
mémoire, PC, interruptions) et chaque interruption prise (`iq`) — de quoi faire une trace différentielle sans
`CYCLETRACE` (trop lent pour un TAS).

**Ce qui reste** (ordre de coût, profil cumulé) : `blk_run` 14 %, `step_inner` 8,8 %, `chain` 5,9 %,
`saturn_run` 3,9 %, `sequential` 3,9 %, DSP SCSP 6,8 %, `cycles_to_event` 3,6 % — le cœur, pas les vidanges.
