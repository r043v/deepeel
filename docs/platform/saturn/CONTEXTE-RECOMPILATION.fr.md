# Journal de reprise de la recompilation Saturn

> **Attention (23 décembre 2026)** : `p1500.pads` et les `.pads` antérieurs sont corrompus (index au
> lieu des boutons). Les mesures de ce document restent comparables entre elles, mais ne jouent pas
> le film TAS. Voir `AUDIT-OPTIMISATION-NIGHTS.fr.md`, « Reprise immédiate ».

Pour reprendre la recompilation, lire et mettre à jour le [plan de travail NiGHTS](AUDIT-OPTIMISATION-NIGHTS.fr.md).

## 21 décembre 2026 — Réduire les instructions hôte par pas SH‑2

Le code actif de GLM se trouve dans `../m0boy-wt/gpu`, branche
`saturn-p7-lto-pgo`. Les points de départ sont `81dbafa` (blocs) et
`e8446d9` (esclave en attente, son HLE, boucles DT). Les modifications de
cette session sont dans ce répertoire de travail, dans `targets/saturn/runtime/sh2.c`,
`tests/saturn_block_test.c` et `CMakeLists.txt`. Elles ne sont pas intégrées
à la branche principale de m0boy. Lire aussi [le plan AOT](RECOMPILATION.fr.md).

### Résultats et limites

NiGHTS, chronologie locale de 1 500 trames, 9 603 mots natifs, projet généré en
Release avec LTO, profil 0. Une exécution par variante. Le numérateur est
`perf stat -e instructions:u` pour tout le processus, périphériques et esclave
compris. Le dénominateur est le nombre de pas du maître annoncé par l'hôte.
Un branchement retardé et son instruction de délai comptent ensemble pour un pas.

| Mode | Pas | Instructions hôte avant | Après | Par pas avant → après | Baisse |
|---|---:|---:|---:|---:|---:|
| HLE | 301 897 044 | 179 713 758 664 | 159 664 972 872 | 595,3 → 528,9 | 11,2 % |
| BIOS US | 372 095 467 | 209 564 562 665 | 195 657 014 563 | 563,2 → 525,8 | 6,6 % |

Les deux états finaux de 8 499 648 octets sont identiques par `cmp` à leurs
témoins respectifs. Empreintes mémoire HLE `2632de972fb16fb8`, BIOS
`786f12d10c6bab88`. Ces observations de l'outil ne prouvent ni l'identité à
chaque trame ni la fidélité au matériel. Le chiffre historique de GLM
(187,68 milliards en HLE) diffère de la recompilation témoin locale.
Toujours reconstruire le témoin dans les mêmes conditions.

Essai synthétique distinct, GCC -O3 x86-64-v3 sans LTO, 30 millions de pas
de `ADD #-3,R1 / DT R2 / BF -4` en WRAM haute à 06002000, R2 initial
10 000 001, esclave éteint. De 10 701 618 042 à 1 725 897 967 instructions
hôte (−83,9 %). Les deux exécutions donnent R1 = 4 264 967 296, R2 = 1,
PC = 06002000 et 50 millions de cycles. Ce cas isole le calcul direct.

### Découvertes, essais et échecs

1. BF sans délai est 8B, 8D est BT/S. Ajouter BF aux blocs, lire les mots
   en largeur fixe et regrouper les horloges de l'esclave en attente a
   suffi pour gagner 3 % en HLE et 1 % avec BIOS. L'esclave actif continue
   de tourner après chaque pas. La remise à zéro sur comparaison du timer,
   une capture en attente ou un écart trop grand empêchent le regroupement.
2. BRA, BSR, RTS, JMP, JSR, BT/S et BF/S peuvent partager le bloc lorsque
   le mot de délai en RAM agit sur les registres. Lire la cible avant
   l'écriture du registre, calculer MOVA à partir de la cible et partager
   le calcul de l'attente MA avec l'interpréteur. Les interruptions masquées
   permettent l'entrée en bloc tant que le masque SR reste inchangé.
   Ensemble, ces changements ont donné 158,06 et 196,68 milliards.
3. Après BF pris, convertir les tours ADD/DT ou ADD #1/CMP/EQ en arithmétique
   hôte. Relire le code vivant, exclure les dépendances, conserver le dernier
   tour et s'arrêter avant l'événement. Gain fort sur la boucle synthétique.
   La version finale coûte environ 1 % de plus en HLE que l'étape 2.
   Ne pas attribuer le gain global à cette transformation.
4. Le test différentiel a révélé que le bloc annonçait deux pas pour un
   budget d'un seul en sortie normale. Compter une fois au point de validation.
   Le profil Saturnus omettait aussi le retour zéro de
   `saturn_sh2_extra_cycles`. BRA 0xA002 avec ADD en délai coûtait alors
   trois cycles en pas simple contre deux en bloc. Le test passe après correction.
   Le test CTest couvre le profil normal. Les trois autres profils ont été
   essayés en recompilant sh2.c séparément avec SAT_COMPAT_PROFILE=1, 2 et 3.

### Reproduire et poursuivre

Depuis memscan, pour le test sans ROM et la génération locale du lecteur
(utiliser un répertoire de sortie neuf, le script remplace son sous-dossier gen) :

```bash
G=$(realpath ../m0boy-wt/gpu)
R=$PWD/output/nights/aot10/reprise
D=$(mktemp -d)
cmake -S "$G" -B "$D/test" -G Ninja -DBUILD_TESTS=ON -DM0BOY_LTO=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/test" --target saturn_block_test
ctest --test-dir "$D/test" -R saturn_blocks --output-on-failure
bash "$R/build.sh" "$G" "$D/player" --coverage "$R/found-joue-2026-12-20.code"
disc=(output/nights/*.cue)
bios="../m0boy/roms/saturn/Sega Saturn BIOS v1.00a (1995)(Sega)(US)(M6).bin"
for mode in hle bios; do
    opts=()
    if [ "$mode" = bios ]; then opts+=(--bios "$bios"); fi
    SATURN_STATE_DUMP="$D/$mode.state" perf stat -e instructions:u,cycles:u \
        "$D/player/build/saturn_host" "${disc[0]}" --mute \
        --pads "$R/p10/tas/p1500.pads" "${opts[@]}"
done
```

Le script local suppose que m0recomp est déjà construit dans le répertoire
de travail. Répéter avec un témoin propre à e8446d9 puis comparer les fichiers
par mode. Les exécutables, journaux et états de cette session sont temporaires
dans `/tmp/satopt` (base, v1, v2, v3, final). Le témoin et final utilisent le
même projet généré avec remplacement du seul sh2.c.

Prochain travail, par ordre de priorité :

- Profiler séparément le maître, l'esclave actif et les périphériques avec BIOS.
  Compter les sorties sur instruction de délai mémoire et les tours réellement
  agrégés avant d'élargir la spécialisation.
- Tester des blocs natifs générés avec registres locaux et vérification des mots
  vivants, en conservant les échéances et la visibilité des accès partagés.
  Le chemin actuel distribue encore les opérations individuelles dans blk_run.
- Comparer les traces d'interruption et les états intermédiaires, prolonger le
  rejeu et ajouter un deuxième jeu. Mesurer cinq répétitions avant de conclure
  sur la vitesse murale.

### Suite du 21 décembre — accès WRAM dans les instructions de délai

Le premier lot est publié dans m0boy sous `3482ee4`. Le lot `4dedbef`
vérifie l'adresse du chargement ou de l'écriture avant de modifier PR ou
le temps du bus. Les accès hors WRAM, non alignés et les chargements
relatifs au PC restent sur le chemin général. Le test différentiel
`saturn_blocks` couvre le post-incrément, le pré-décrément et le repli.

- Boucle synthétique `AFFE 6312` (BRA sur soi, MOV.L @R1,R3), 3 millions
  de pas, R1 en WRAM haute, GCC -O3 -march=x86-64-v3. Le compteur passe
  de 2 738 921 858 à 1 891 438 112 instructions hôte (−30,9 %).
- Même rejeu NiGHTS que ci-dessus, variante `slots`. HLE 155 719 253 689
  (−2,47 % depuis 3482ee4), BIOS 194 985 928 401 (−0,34 %).
  Les deux états finaux correspondent octet par octet au témoin GLM.
  Le gain synthétique se dilue nettement avec le BIOS.

### Sommes décroissantes et doublements — m0boy `184866c`

Pour `ADD Rm,Rn / DT Rm / BF`, k tours ajoutent k × Rm − k(k−1)/2.
Le produit triangulaire passe en 64 bits avant division. Pour ADD Rn,Rn,
un décalage suffit, avec résultat nul dès 32 tours. Les deux chemins
gardent les bornes précédentes. Test différentiel réussi avec compteur
initial nul et budgets de part et d'autre du seuil de 32 tours groupés.

Boucle `312C 4210 8BFC`, R2 initial à 10 000 001, 30 millions de pas,
mêmes options GCC. De 10 108 427 041 à 1 732 970 282 instructions hôte
(337 à 58 par pas, −82,9 %). Même R1 final et 50 millions de cycles simulés.
Sur NiGHTS, variante `sum`, états finaux identiques au témoin GLM en HLE
et BIOS. Compteurs respectifs de 155 719 162 604 et 194 985 906 638.
Pas de gain significatif sur ce jeu par rapport à `slots`. Pour la suite,
privilégier le profilage des chemins fréquents avec BIOS avant de spécialiser
d'autres boucles.

### Mixeur HLE — m0boy `d550705`

Profil HLE avant cette modification, `perf record -e instructions:u -c 2000000`
sur sum.exe. Les symboles blk_run, saturn_devices_tick.part.0 et
saturn_snd_tick représentent respectivement 27,68 %, 15,33 % et 11,95 %
des échantillons. Le LTO regroupe plusieurs fonctions dans ces chiffres.

Le mixeur mémorise le minimum des échéances des voix actives. PEG ou PLFO
impose une réévaluation immédiate. Les changements de boîte de commande et
de statut restent contrôlés à chaque appel. Les deux réinitialisations
invalident déjà le cache. Un futur changement des échéances hors mixeur
devra aussi l'invalider. Tests saturn_mix et saturn_blocks réussis.

Variante mix, 152 638 157 467 instructions en HLE (−1,98 % depuis sum),
194 958 335 417 avec BIOS (écart négligeable). Les états finaux des deux
rejeux correspondent au témoin GLM. Rejeu muet, aucune comparaison PCM.
Pour reproduire, copier aussi saturn_hle_internal.h et saturn_hle_sound.c
dans le runtime généré. Prochaine cible à profiler, le coût par appel de
saturn_snd_tick quand le 68000 attend.

### DSP SCSP — m0boy `cff0191`

Le profil attribuait 11,95 % à saturn_snd_tick. L'assemblage annoté montre
que le compilateur y a intégré le DSP, donc cette part ne mesure pas le
68000 seul. Dans chacun des deux états finaux NiGHTS, 104 des 128 mots
DSP valent zéro. Un tel mot remplace SFT par une fonction de TEMP et FRC.
Une fois la file mémoire vide, une seule évaluation suffit pour toute la
série. Le programme entièrement vide conserve son traitement antérieur.

Le test saturn_dsp force le chemin individuel avec le bit ignoré de w0 et
compare 128 échéances de lecture, avec écriture en attente. Variante dsp,
états finaux identiques au témoin GLM. HLE 143 378 646 001 instructions
(−6,07 % depuis mix), BIOS 190 838 250 448 (−2,11 %). Inclure à présent
saturn_scsp_dsp.c dans les copies vers le projet généré.

### Bus 68000 et voix actives — m0boy `f1602b7`

Les lectures ordinaires du 68000 passent directement par la RAM sonore.
Les traversées de miroir, les registres et le diagnostic gardent la boucle
par octet. Le mixage parcourt les bits actifs en ordre croissant et évite
le panoramique direct sans sortie audio. Le DSP reçoit toujours ses entrées.
Test saturn_sound_cpu avec vecteurs, code dans le second miroir et lecture
longue à cheval. Les quatre tests Saturn ciblés passent.

Variante bus68, ajouter saturn_m68k.c au runtime généré. HLE 142 139 502 492,
BIOS 189 760 545 663 instructions, états finaux identiques au témoin GLM.
Le rejeu muet ne mesure pas la qualité du PCM. Le 68000 utilise encore
md_full_step_interp. Pour un futur chemin natif, examiner MD_NATIVE_BUS_STEP
dans targets/megadrive/runtime/md_full_cpu.c et ng_native_run dans
targets/neogeo/runtime/neogeo_m68k.c. Le pilote réside en RAM modifiable,
donc vérifier les mots vivants et respecter les interruptions entre pas.
Mesurer d'abord les PC fréquents après ces optimisations.

## 68000, variante native68, m0boy c66c835

Sur bus68 en HLE, perf record attribue 30,22 % des échantillons à blk_run,
13,01 % à saturn_devices_tick.part.0 et 2,02 % à sat68k_md_full_execute.
Un build séparé instrumenté dans md_full_step_interp compte 19 286 894 pas.
Les PC 10f2, 10f4, 1108 et 110c totalisent 10 011 095 passages (51,9 %).
Le relevé en RAM à la trame 1100 montre MOVE.B (A0),D0, BEQ.W,
LEA d16(A0),A0 et DBF D7. Ces fréquences par PC ne mesurent pas les
succès du chemin natif.

Spécialisation C par opcode activée uniquement pour Saturn (MD_SOUND_NATIVE).
Pas de recompilation générale de blocs. La fenêtre de lecture du cœur MD
pointe sur la RAM vivante du premier miroir sauf le dernier octet.
Le second miroir sert de référence interprétée au test différentiel sur
20 tranches avec modification du déplacement puis de l'opcode. Les quatre
tests Saturn passent. Pour reproduire, recopier aussi runtime/CMakeLists.txt
et dependencies/megadrive/runtime/md_full_cpu.c depuis les cibles respectives.

Même rejeu muet, une mesure par mode, cmp identique aux deux états GLM.
HLE 139 390 273 391 instructions hôte (461,7 par pas maître, −1,93 % depuis
bus68), BIOS 188 081 733 583 (505,5, −0,88 %). Gains combinés fenêtre et
spécialisation. Prochaine priorité, profiler les instructions de blk_run et
mesurer le coût du recalcul des échéances des périphériques.

## SH-2, lecture de FTCSR, m0boy 00ae46b

Profil native68 HLE, perf annotate situe les points chauds autour de la
lecture de blk_kind et de la fin de pas. Un build instrumenté sans en-tête
natif relève 31 722 632 tentatives de 6020 dans blk_run (les replis peuvent
compter deux fois). La séquence 4310 8902 6020 2018 89fa teste le bit
de capture de FTCSR en décrémentant un compteur. Ne pas sauter la lecture
du minuteur, elle synchronise les périphériques avant de lire puis force
une seconde mise à jour en fin de pas. Le chemin direct de MOV.B conserve
ces deux étapes, le coût du bus et le rattrapage de l’esclave.

Variante ftcsr avec sh2.c seul depuis native68. HLE 132 945 381 278
instructions (−4,62 %), BIOS 188 659 367 624 (+0,31 %, légère régression
à surveiller). Deux états finaux identiques à GLM et quatre tests Saturn
verts, dont débordement du compteur avant lecture, avec et sans cache.
Essai suivant, consommer BT/BF après une opération sur registre.

## SH7604, comparaisons du minuteur, m0boy 982ee7a

Essai pair écarté. Consommer BT/BF après une opération registre dans
blk_run donne 132 662 334 416 instructions HLE et 188 740 069 660 BIOS.
Faible gain HLE, nouvelle régression BIOS. Le fichier pair.c reste dans
/tmp/satopt uniquement.

Variante frt depuis ftcsr, ajouter saturn_devices.c et saturn_devices.h.
Lorsque les deux comparaisons sont à FFFF, le compteur avance sans tester
les distances tant que le résultat reste sous FFFF. À FFFF le prochain
événement est le débordement. Sinon calcul modulaire des distances dans
[1, 65536]. Test des transitions et du cas de seuil déjà atteint dans
saturn_blocks. Comparaison locale /tmp/satopt/frtcheck.c avec 00ae46b
sur deux millions de cas dont tous les compteurs aux seuils par défaut,
aucune différence de distance, registres ni accumulateur. Quatre tests verts.

Une mesure par mode, états finaux identiques à GLM. HLE 132 047 589 319
(437,4 par pas maître), BIOS 187 649 999 135 (504,3). Depuis native68,
−5,27 % et −0,23 %. La régression BIOS de ftcsr est résorbée sur ce rejeu.
Suite possible, profiler les synchronisations restantes autour de FTCSR,
en conservant les deux instants observables et les IRQ.

### C direct par adresse, 21 décembre 2026

Le profil v1 par opcode ne contient ni adresse ni ordre. Nouvelle collecte
optionnelle `SATURN_BLOCK_PROFILE=/tmp/satopt/hot.blocks` sur le lecteur
sans fenêtre. Une table bornée conserve la fréquence, le PC et les 16 octets
en RAM à l'entrée de blk_run quand le maître peut différer l'esclave.
Garder ce fichier local. Ajouter `--coverage /tmp/satopt/hot.blocks`
au profil de 9 603 mots. Voir targets/saturn/PERF.fr.md côté m0boy.

Le C émis dans runtime/saturn_blocks.inc décrit directement les opérations
sur les registres et facture les cycles une fois. Le budget doit rester
strictement avant la prochaine échéance de l'ordonnanceur existant. Les
accès périphériques restent synchrones, y compris les lectures de FTCSR.
La trace prise depuis TST saute au DT et s'arrête juste avant la lecture.
Le BT avant qui suit DT exclut déjà cette boucle de wait_loop. Repli
si octets différents, attente de bus, sortie de boucle ou budget trop court.

Essais locaux NiGHTS p1500. Premier essai trace, 15 adresses et précontrôles
systématiques, 134 271 832 123 instructions HLE et 186 762 106 605 BIOS.
Deuxième essai narrow, deux adresses, mais calcul RAM encore avant le test
du PC dans le désassemblage GCC, 136 058 719 427 et 189 645 202 717.
Ces deux variantes ont été écartées. Les quatre états finaux concordent.

Troisième essai direct, calcul RAM déplacé après sélection du PC,
132 646 078 645 et 186 451 893 162. Le rejet de tout MA_until futur
écartait précisément la trace après la lecture du timer. La version
retenue (m0boy 79dd906, variante stall) facture en une fois l'attente
du premier fetch aligné, qui arrive un cycle plus tard si PC & 2.
Le compteur natif HLE (mots spécialisés et traces confondus) passe de
16 418 805 à 44 906 352 entre direct et stall. Pas de changement du
compteur natif BIOS entre les deux. Le petit gain BIOS sur la référence
ne peut donc pas être attribué à cette gestion de l'attente.

Mesure locale unique par mode, processus complet sous perf, mêmes
états finaux binaires par cmp que la référence GLM sur les deux modes.
HLE 126 255 078 951 instructions pour 301 897 044 pas, soit 418,2
(−4,39 % depuis frt). BIOS 186 436 237 717 pour 372 095 467 pas,
soit 501,0 (−0,65 %). Les cycles hôte BIOS montent de 54,88 à 55,81
milliards sur cet essai. Aucun gain de temps BIOS établi. Cinq tests
Saturn verts dont saturn_traces qui compile réellement le C émis.
Profil invalide refusé et suppression du fichier généré vérifiée quand
on régénère sans profil. Pas de comparaison PCM ni trame par trame.

Suite envisagée pour supprimer les contrôles de destination sur les
arcs directs, lier les blocs connus et invalider les blocs RAM sur les
écritures CPU, esclave, DMA, DSP, HLE et restauration d'état. Conserver
une sortie pour les cibles indirectes inconnues et les événements.

### 514b3d6 — retour direct après lecture FTCSR

Sur le motif profilé TST / BT / DT / BT / MOV.B @R2,R0, le C garde
la boucle jusqu'à une sortie, avec validation des dix octets à l'entrée.
Les écritures bus WRAM invalident le lien sans distinguer les pages.
Durée limitée à cet appel, aucun cache persistant entre deux passages
HLE ou restaurations. Le profilage des entrées coupe ce lien. Les deux
synchronisations du timer et les vérifications IRQ restent par tour.
Les cinq tests Saturn passent, dont une réécriture DMA de DT R3 en DT R4
à la fin de MOV.B et les budgets de 5 à 30 pas comparés à l'interpréteur.

Reproduction locale par /tmp/satopt/gen6 après reconstruction de m0recomp
et copie de saturn.h et saturn_bus.c dans base/gen/runtime. NiGHTS p1500,
variante linked comparée à stall, un passage par mode. Les deux dumps
finaux sont identiques à base. HLE 124 336 700 170 instructions hôte
(−1,52 %, 411,9 par pas maître), 52 028 304 mots natifs. BIOS
186 568 662 791 (+0,07 %, 501,4 par pas), mots natifs inchangés.
Cycles hôte HLE 34,89 milliards, BIOS 56,16 milliards. Pas de gain BIOS
observé. Pas de vérification audio ni des états intermédiaires.

Suite proposée, profiler séparément le BIOS et mesurer le coût des deux
synchronisations par lecture avant de regrouper les tours sans événement.

### 8b08a48 — regrouper les tours avant échéance

Profils perf de linked via /tmp/satopt/ph et pb. En HLE, environ 23 %
des instructions dans les ticks périphériques et cycles_to_event. BIOS,
27 % blk_run, 11,7 % step_inner et 8 % wait_loop. Le mode fenêtre
utilise déjà Vulkan pour VDP1 et VDP2 quand disponible. Les mesures
sans fenêtre ne justifient pas un transfert GPU des timers séquentiels.

Après le premier MOV.B, calcul direct des tours avant événement à partir
de MA = (t + 13) & ~1, de la parité et de l'alignement. Dernière lecture
synchronisée, garde sur le mixeur HLE. La variante laps pouvait manquer
un débordement juste après la lecture. Reproduit en coupant le son de la
fixture pour activer le regroupement, corrigé en vérifiant FTCSR courant.
Tests des deux alignements, échéances 35 à 55, IRQ niveau 12, DMA,
budgets 5 à 30. Six tours sans événement passent de 12 à 4 synchronisations.
Cinq tests Saturn verts. Le dispositif reste local à la boucle FTCSR.

Variante events via run-fast, p1500 identique à base par cmp final en
HLE et BIOS. HLE 118 656 966 211 instructions (393,0 par pas, −4,57 %
depuis linked), 33,74 milliards de cycles. BIOS 186 966 002 685 (502,5
par pas, +0,21 %), 55,11 milliards de cycles. Un essai par mode, sans
comparaison PCM ou intermédiaire. Suite, profiler les attentes du SH-2
esclave sous BIOS, notamment wait_loop et ses lectures répétées.

### d7c22ee — attente du SH-2 esclave et campagne NiGHTS

État BIOS p1500, PC esclave 06005fa0. Autour de cette adresse,
6020 2018 8dfc 7401 lit FTCSR, teste le bit de capture et incrémente
R4 dans le créneau de BT/S. Le compteur est observable. Chaque pas
relit le mot en RAM et garde le tick local, le maître peut intervenir
avant le suivant. Masque 15 requis. La recherche d'attente simple
s'arrête sur BT/S ou BF/S, déjà exclus par le décodeur du corps.
Le premier test cumulait à tort les cycles différés du maître en
recalant son horloge. Après correction, comparaison à chaque pas
sur les deux alignements avec et sans cache, changement du bit,
débordement du compteur et sortie de boucle. Cinq tests Saturn verts.

run-fast slave, une mesure LTO, états finaux p1500 identiques à base.
BIOS 163 282 194 285 instructions utilisateur (438,8 par pas, −12,67 %
depuis events), HLE 118 805 971 484 (+0,13 %). Mesure du processus,
sans comparaison PCM. La réduction concerne surtout le vrai BIOS.

Le watch obi/watch-fix.log finit à 69 997, mais la carte de
aot10/reprise/p10/cov/live4 s'arrêtait à 6 552. TASVideos via tasdb
confirme 3810M, BizHawk 2.2.1. Relance dans output/nights/native-20261221
avec campaign.sh, full.log et full/ (film et démo, puis inférence).
Premier démarrage interrompu car il ouvrait aussi des tâches aléatoires.
Surveiller la RAM et les reprises dans full.log. Conserver séparément
la génération provisoire current/ et celle après la campagne.

### 21 décembre — Collecte native pilotée par deepeel

Sur Unix, définir DEEPEEL_SAT_NATIVE avec le chemin absolu de m0recomp
et éventuellement DEEPEEL_SAT_SEED avec celui du premier saturn_host.
La campagne auto Saturn lance tools/saturn_native.py dans son propre
groupe, avec les films de cette version et le BIOS. saturnpads résout
le film via TASVideos. Le lecteur rejoue les 1 500 premières trames,
puis tout le film avec le binaire régénéré. Chaque tour fusionne les
mots dans found/native.sh2 et les blocs dans native/hot.blocks
(maximum par adresse et contenu pour éviter de recompter le préfixe).
Le moteur conserve la provenance des octets du disque et le PNG.
Ce processus supplémentaire ne remplace pas le moteur des fourches.
La fin de campagne interrompt le lecteur s'il travaille encore.

Les sources et binaires restent sous native/round-*. Le lien current
n'est remplacé qu'après comparaison des états du préfixe entre génération
et utilisation PGO, et avec le lecteur initial au premier tour.
Test de fusion par python3 tests/test_saturn_native.py.
Le premier essai NiGHTS 3810M retrouve 786f12d10c6bab88 à 1 500 trames,
11 685 mots après union, dont 9 925 générés, et 17 771 blocs.
Échec évité lors du premier build, CMake résolvait pgo depuis le dossier
du disque. Reprise avec un chemin absolu par tour. Journaux iter2.log
et full/native.log sous output/nights/native-20261221. Vérifier ensuite
la publication du lecteur et les 69 997 trames. Le binaire Linux initial
a passé les comparaisons BIOS et HLE. Windows reste à traiter, le lien
MinGW avec -fprofile-generate échoue sur les symboles libgcov.

### 22 décembre — NiGHTS 3810M terminé

Campagne iter2.log complète, 69 997 trames, stalled=0. Inférence terminée.
Observations deepeel sur 17 233 276 octets, 0,8 % de code et 66,0 %
de données, soit 66,8 % hors suspects. Le lecteur natif a atteint
la trame 69 997 avec le hash cb4d95eba59b387d. Le dernier tour natif
avait 12 890 mots et 24 220 blocs. La fusion finale donne 13 884 mots,
soit 994 de plus, et m0recomp génère 11 697 mots natifs.

Dans output/nights/native-20261221, sauvegarde final/coverage contrôlée
avec final/coverage.sha256, PNG, profils, rapports et couverture binaire.
final/merged.code identique à la couverture SH-2 archivée. Génération
final/source depuis d7c22ee avec les blocs du film complet. Reprise via
build-final.sh final linux et build-final.sh final win, journaux sous
final/. Vérifier les états BIOS et HLE et la collecte MinGW sous Wine
avant de retenir les exécutables.

### 22 décembre — Validation des exécutables finaux

Linux LTO + PGO, états BIOS et HLE identiques aux références à 1 500
trames. Windows nécessitait libwinpthread-1.dll puis le mappage des pistes
de données et MODE2 (m0boy dab1050, cinq tests Saturn réussis).
MinGW avec compteurs d'arcs et export gcov-win.c sous Wine, puis LTO et
utilisation PGO. Même hash BIOS 786f12d10c6bab88 à 1 500 trames sous Wine
et Linux. Pas de rejeu intégral avec ces deux derniers exécutables.
Sous final/, archives saturn-windows.zip et saturn-source.tar.gz,
linux/saturn_host et empreintes binaries.sha256. Le source archivé
inclut le correctif Windows postérieur à la compilation Linux.

### Mesure Linux du 22 décembre, final/bench

Même lecteur final Linux, BIOS US, --mute --pads p1500.pads sans fenêtre.
Un passage par mode, états binaires identiques à 372 095 467 pas maître.
Natif 11,972 s et 144 913 968 695 instructions hôte utilisateur.
--interp seul 14,193 s et 173 751 366 231, les blocs restent actifs.
--interp avec DEEPEEL_SAT_NOCHAIN=1 et DEEPEEL_SAT_NOBLOCK=1
16,516 s et 211 653 590 948. Attentes accélérées, 68k et périphériques
communs. Débit natif ×1,38, instructions hôte −31,5 % face au dernier mode.
Ces mesures ne représentent ni le rendu en fenêtre ni la campagne de couverture.

### NiGHTS — cadence HLE et démarrage du second SH-2 (22 décembre 2026)

Retour en partie de l'utilisateur, BIOS à 75 %, HLE affiché à 100 % mais
progression ressentie à 10–20 %. Le titre divise la fréquence de fin de trame
par 59,82 Hz en NTSC. Une attente du maître laisse avancer ce compteur.

À 1 500 trames, le dump HLE contenait 06004334 à VBR+50 et le stub
06000646 à VBR+250. Le BIOS US fait l'inverse. Sa routine à 06000784
multiplie le numéro par quatre. Le masque HLE 7F repliait 94 sur 14.
Correction m0boy a4633da, avec restauration du vecteur 94 et signature
2RDS à 06000244 au SSHON, comme dans la séquence de reset du BIOS.
Test de non-régression SET/GET, SSHON et remise à zéro, 5/5 tests Saturn.

Sur le préfixe 3D de 1 500 trames, esclave actif à la trame 14, PC final
06005FA2. Un échantillon maître en fin de chaque trame donne 613 puis 0
dans les deux attentes FTCSR (0602F24A–252 et 0601F172–17A). Ce comptage
ne mesure pas un gain en fps. Sans entrée, les captures de cinématique
aux trames 1800 à 3000 sont visuellement similaires. Les deux premiers
essais simultanés sous Xvfb ont eu un conflit possible sur le même affichage et donné des
scènes différentes, donc à écarter. Refaire les comparaisons sur écrans
séparés et avec les mêmes commandes.

Contrôle sur deux écrans Xvfb séparés, rendu logiciel sans son, Start
5 trames sur 90 (slave-fix/view/test.p1). L'ancien lecteur reste sur
Select Diary de 1500 à 3300 aux relevés espacés de 300 trames. Le correctif
LTO atteint Spring Valley à 1500, en jeu à 1800. Ces captures mesurent la
progression par trame, pas le débit en fenêtre Vulkan.

Lecteur Linux LTO + PGO dans output/nights/native-20261221/slave-pgo/linux.
Le script historique échoue au cmp HLE contre l'ancien état, attendu.
Comparaison binaire avec le LTO corrigé réussie (c15262e1f0fe8ed1).
BIOS identique à final/bench/native.state (786f12d10c6bab88).
1500 trames sans fenêtre, 14,359 s HLE et 11,637 s BIOS. À profiler ensuite
en partie avec rendu et son pour expliquer les 75 % BIOS.

### Audit en partie du 22 décembre 2026

[Mesures et plan d’optimisation NiGHTS](AUDIT-OPTIMISATION-NIGHTS.fr.md).
Relevés dans native-20261221/audit-jeu, quatre passages Vulkan sous Xvfb.
BIOS libre 71,82 trames/s, cadencé 54,02, HLE libre 65,61.
Les 75 % sur bureau restent à reproduire. Deux limites identifiées,
remise à zéro du retard et traces C conditionnées à un esclave inactif.
Prochain essai proposé, rattrapage plafonné à une trame puis cache du
décodage des attentes. Aucune modification du lecteur pendant cet audit.
