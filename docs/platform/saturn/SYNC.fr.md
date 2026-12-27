# Saturn — recherches de synchronisation (journal)

Ce fichier reporte les recherches **spécifiques** de synchronisation, jeu par
jeu : mesures, essais, hypothèses infirmées, commandes de reproduction. L'état
général de la plateforme et les règles communes sont dans
[README.fr.md](README.fr.md) ; la référence matérielle détaillée dans
[MATERIEL.fr.md](MATERIEL.fr.md).

- [Partie A — NiGHTS into Dreams…, TAS 3810M](#partie-a--nights-into-dreams-tas-3810m)
- [Partie B — autres rejeux (Clockwork Knight, Bomberman…)](#partie-b--autres-rejeux-clockwork-knight-bomberman)

---

## Partie A — NiGHTS into Dreams…, TAS 3810M

---

### Départ du film et références du 20 décembre 2026

TASVideos identifie la publication 3810M comme un film BizHawk 2.2.1
de 69 997 trames. Avec le BIOS US et `DEEPEEL_SAT_CART=backup`, le noyau
et la capture DSY utilisent désormais `dp_tas_pad_index`. Le profil
`DP_TAS_PAD_SHIFT=1`, `DP_TAS_PAD_SHIFT_FROM=auto` laisse les entrées
du BIOS intactes. Le jeu réutilise la dernière entrée à la transition.
Dans le duo, la trame 484 a reçu l’entrée 483. Détecter la transition
à chaque démarrage. L’attract sans entrée atteint l’IP à 680.

La capture de 1 800 trames avec cartouche backup est identique avant et
après mutualisation de l’index. Ce contrôle interne ne résout pas la
désynchronisation signalée au boss vers 8 800. Pour la comparer à Saturnus,
séparer le BIOS du jeu et n’appliquer `--lag-b 1` qu’après la transition
(A m0boy, B Saturnus). Ne pas modifier le film.

La référence de [recompilation](RECOMPILATION.fr.md) utilise m0boy
`5f17b6c`. Une autre construction locale avec des modifications de timing
LDS.L, LDC.L et STC.L diverge de cette référence dès la trame 44, avant
l’entrée IP. Le premier écart WRAM est à +0x1f9b. Reproduire sur la même
révision avant d’attribuer un écart aux régions.

La suite complète de `build` a donné 237 réussites, 13 échecs et un test
ignoré (`lr_gambatte_parity`). Les tests `core` et `coverage` passent.
Échecs Saturn et SH-2 sous les noms CTest suivants.

- `saturn_scu_dma`, `saturn_sound_byte_0`, `saturn_sound_byte_1`, `saturn_hblank`
- `saturn_native`, `saturn_slave`, `saturn_bus`, `saturn_cd`, `saturn_mode2`
- `saturn_vdp`, `saturn_vulkan`, `sh2_timing`

Les écarts VDP1 Vulkan se reproduisent séparément, y compris avec Lavapipe.
Le treizième échec est `native_chain` sur la fixture Game Boy.

## Contexte historique du 14 décembre 2026

Les mesures ci-dessous décrivent les versions de décembre à leurs dates respectives.

#### NiGHTS en jeu — listes VDP1 et hachures (14 décembre 2026)

**Correctif m0boy `a4ba97f`.** Reconstruire `saturn_host` et deepeel.
La fenêtre reste en 4:3 quand le titre passe en 704 × 224. Les dimensions
des captures restent inchangées. Le blocage survient plus tard en 352 × 224.

La session manuelle US avec BIOS US est indépendante du TAS 3810M. Le
premier lancement passait `DEEPEEL_SAT_SOUND_WRITE=1`, mais l’hôte
ignorait cette option. Il la lit désormais. Pour reproduire la chronologie
de cette session, laisser cette variable absente. La commande de lancement
depuis `output/nights` est la suivante.

```sh
env -u DEEPEEL_SAT_SOUND_WRITE ../../../m0boy/build/bin/saturn_host \
  *.cue --bios ../../../m0boy/roms/saturn/*BIOS*US*bin --window
```

**Blocage.** Le pilote AMD a signalé un dépassement de délai pour les deux
processus. Dans la seconde session, perte du contexte Vulkan après 11275,
puis repli logiciel. Après 11279, une alarme de quatre secondes a arrêté
le débogueur dans `v1_quad`. Le compteur du dessin atteint alors 11280.

À 11276, le transfert SCU de `060e2000` vers `05c06000` sur `0x6382`
octets écrit la fin de liste à `05c0c360`. À 11278 le SH-2 maître, PC
`0600cffe`, y écrit de nouveau. La commande à `0xc380` vise alors
`0x6410`. L’ancien parcours revient au même couple adresse et retour
après 2 104 commandes. L’alignement sur 32 octets de Saturnus ramène la
cible à `0x6400` et le parcours à 315 commandes. Une autre liste revient
à zéro à 11177 même après alignement. Les deux moteurs détectent désormais
les cycles et respectent l’unique adresse de retour. La raison de la
croissance du transfert de 32 octets toutes les six trames reste à établir.

**Hachures.** Le rendu logiciel laissait le fond NBG3 recouvrir la scène.
Les fenêtres par ligne de WCTLB (`0x8f00`) le découpent. Pour retrouver
le paysage, il faut aussi composer le fond en rotation RBG0 et appliquer
l’addition des couleurs de NBG1 (`CCCTL=0x0502`).

**Vérifications locales.** Dans `output/nights/trace-913919/`, le fichier
`pads` contient la trame, le PC maître et le masque des boutons déjà
appliqués au début de la trame. Le rejeu CPU a retrouvé les 11 280 PC.
Après les derniers changements, le rejeu depuis l’état 10800 a donné les
résultats suivants avec Vulkan logiciel (lavapipe).

- Les 17 listes isolées ont produit des tampons VDP1 identiques octet par
  octet sur CPU et Vulkan. Le dessin CPU à 11280 a pris 0,91 ms sur cette
  machine. Ces temps concernent le dessin isolé.
- La seconde liste cyclique (états 11123 à 11185) dessine maintenant en
  6,3 à 10,3 ms au lieu d’environ deux secondes, sans plus atteindre le
  plafond de 8 192 commandes. Ses six états rendent des tampons identiques
  octet par octet entre CPU et Vulkan (`result2`).
- De 10800 à 11279 inclus, les 480 images composées à partir des mêmes
  tampons de sprites sont identiques pixel par pixel (`watch`). Ce contrôle
  ne compare pas les images à une Saturn réelle. Il ne valide ni le pilote
  AMD après correction ni la disparition de tout clignotement dans le jeu.

Les tests synthétiques `saturn_vdp` et `saturn_vulkan` couvrent
l’alignement des liens, les coordonnées, les appels imbriqués, les
fenêtres, la rotation et l’addition des couleurs, sans données du jeu.

#### Reprise — effacement de la VRAM du VDP2 (14 déc.)

**Tick à 908 contre 912 dans Saturnus.** Reprendre la commande BIOS US
de la section « écriture différée en RAM son » avec `mode=1` et ajouter
`DEEPEEL_SAT_SOUND_BYTE=1 DEEPEEL_SAT_VDP2_WORD=1`. Reconstruire avec
le `sh2.c` local de m0boy. L’option VDP2 est inactive par défaut et
dépend de `DEEPEEL_SAT_SOUND_WRITE=1`. Ne pas cumuler avec un coût
global `DEEPEEL_SAT_BBUS_WRITE`.

**Film intact, sans PADLATCH, échec au journal confirmé à 1700.**
Avec le binaire reconstruit dans `build-nolto`, `WATCHW=0604952c:4`
(préfixe `DEEPEEL_SAT_`) montre la création de la liste à 1305 par
`06049196`, puis son effacement à 1432 par `06049384`. Au second
rejeu avec `DEEPEEL_SAT_WATCHR=06047f1e:2`, le gestionnaire `0604936c`
lit deux fois zéro à 1306. À 1432 il lit zéro puis `0040` (A), à
`clock=646710983`, seize cycles avant l’effacement. Les captures montrent
« NIGHTS » à 1400 puis « A » à 1450 et 1700 sur « Select Diary ».
Comparer en priorité le déclenchement de la création de liste à 1305
avec l’appui B de 1302. Les 24 tests Saturn passent, dont les deux
modes de `saturn_vdp2_word`.

| Repère | Son seul (deux options) | Son et VDP2 | Saturnus |
|---|---:|---:|---:|
| Second Play `4ddf` | 707 | 707 | 708 |
| Effacement `060b9b42` | 739–741 | 739–742 | 742–745 |
| Décompte `0600dbb4` | 741–748 | 742–749 | 745–752 |
| Play `1d8f` | 748 | 749 | 752 |
| `02ea` | 799 | 801 | 801 |
| `0263` | 816 | 818 | 818 |
| `0b2e` | 872 | 874 | 875 |
| Tick, PR `06044e7e` | 907 | 908 | 912 |

**Décomposition sans l’option VDP2.** Après le second `4ddf`, la commande
`11ff` arrive à 708 contre 710. La sortie `060b9ce2` est prise 33 fois
sur 32 trames de chaque côté (708–739 contre 711–742). La première trame
compte deux sorties. Cette phase conserve les trois trames d’avance.
La boucle suivante écrit quatre mots nuls par tour à partir de
`25e00000`, avec un pas de huit octets et 65 536 tours, soit 512 Kio.
La dernière boucle décrémente R7 de `000c3500` à zéro, soit 800 000
tours de chaque côté. Elle dure sept trames d’écart entre début et fin.

**Coût isolé.** Le maximum de passages par trame à `060b9b42` vaut
56 413 contre 23 933. Le premier correspond à huit cycles par tour
chez deepeel, le second à vingt chez Saturnus. Dans `scu.inc`, une
écriture de 16 bits au VDP2 occupe le bus cinq cycles. L’essai partage
l’échéance des écritures son avec les stores de 16 bits du maître en
VRAM VDP2, hors DMAC. Le maximum descend à 22 566 (vingt cycles par
tour). Les deux émulateurs n’ont pas le même budget de cycles par trame.
L’écart entre les horloges du tick avec et sans l’option est de
788 767 cycles deepeel, dont 786 432 attendus pour l’effacement seul.

**Fin du chargement sans l’option VDP2.** À partir de 740, les quatre
séries de trames actives à `0600704c` totalisent respectivement 96 069,
12 707, 206 530 et 36 608 passages dans les deux émulateurs. La dernière
série dure 31 trames des deux côtés (876–906 contre 880–910).
Après `0b2e`, les 54 secteurs sont lus en 17 commandes. Le quatrième
secteur arrive à +4 des deux côtés, le huitième à +6 contre +7, le
dernier à +33 contre +34. La commande `4800` suit à +34 contre +35.
Le tick arrive encore une trame plus tard contre deux chez Saturnus.

**Reproduction des comptages.** Utiliser les sondes PCHIT des deux
émulateurs décrites plus bas, avec la fenêtre 705–915 et les quatre PC
`060b9ce2,060b9b42,0600dbb4,0600704c`. Depuis la racine, lancer
`python3 tools/saturn_cd_intervals.py --pc 060b9b42 dp.log ref.log`.
Les lignes de même trame des deux SH-2 de la référence sont additionnées.
Chaque ligne de sortie donne la première et la dernière trame incluses,
le total et le maximum par trame. Les séries sont coupées aux trames
sans passage. Pour isoler le dernier chargement, commencer à 740.

**Avec l’option VDP2**, la dernière série de 36 608 passages tient
sur 30 trames (878–907), contre 31 (880–910). Le dernier secteur
arrive à +32 contre +34 et `4800` à +33 contre +35. Les deux routines
suivantes ont aussi les mêmes nombres de passages, répartis autrement.

| PC | deepeel 907, 908 | Saturnus 910, 911, 912 | Total |
|---|---:|---:|---:|
| `0601ef40` | 33, 226 | 75, 163, 21 | 259 |
| `0600d4d0` | 512, 2 688 | 768, 2 164, 268 | 3 200 |

**Suite.** Comparer le temps entre deux entrées à `0600d4d0` et le
coût du corps de copie `0601ef44..0601ef4e` sur les trames 908 et 911.
Le seul nombre de trames actives ne mesure pas ce coût, car la première
et la dernière trame sont partielles. En amont, comparer l’attente dans
`0606ab00` entre le second `4ddf` et `11ff` (Saturnus 708–710).

#### Reprise — lectures d’un octet sur le bus B (14 déc.)

**Dernier résultat.** Avec les deux options `DEEPEEL_SAT_SOUND_WRITE=1`
et `DEEPEEL_SAT_SOUND_BYTE=1`, le tick arrive à **907**, encore **5 trames
avant Saturnus**. Reconstruire avec la modification locale de
`targets/saturn/runtime/sh2.c` dans m0boy, puis ajouter
`DEEPEEL_SAT_SOUND_BYTE=1` à la commande de la section suivante avec
`mode=1`. Laisser `DEEPEEL_SAT_BBUS_READ` absent, car il a priorité.
**Le film intact échoue au choix du journal.** Rejeu jusqu’à 1700 sans
PADLATCH, avec `DEEPEEL_SAT_WATCHW=0604952c:4` à la place de la sonde
du tick. À 1302, `06049196` écrit 1. À **1303**, `06049384` remet le
compteur à zéro. La saisie contient « A » à 1400 puis « AA » à 1450 et
1700, au lieu de passer à Dreams puis à l’introduction du niveau.

Le décalage temporel est antérieur à cet échec. Sur les 932 premières
trames, les 15 commandes Play `1080` ont les mêmes paramètres dans le
même ordre, mais une seule tombe à la même trame. Écart absolu moyen
de 3,2 trames, maximum de 10. Le premier Play arrive à 230 contre 231.
Ces comparaisons portent sur Saturnus, sans mesure sur console.

| Repère | Écritures seules | Écritures et lectures d’un octet | Saturnus |
|---|---:|---:|---:|
| Premier Play `4ddf` | 690 | 698 | 706 |
| `4ddf ff80` | 707 | 707 | 708 |
| `1d8f` | 747 | 748 | 752 |
| `02ea` | 792 | 799 | 801 |
| `0263` | 809 | 816 | 818 |
| `0b2e` | 865 | 872 | 875 |
| Écriture `060d2880`, PR `06044e7e` | 900 | 907 | 912 |

**Identification du chemin.** Tracer la trame entière avec
`DEEPEEL_SAT_INSTR=755:00000000:ffffffff` (écritures seules). Côté harnais
Saturnus, étendre la sonde `REF_INSTR` à toute la trame 798. Découper
entre deux `pc0=0600704c` et entre deux `pc0=06007050` respectivement.
Les 195 PC du tour de 388 cycles (155 cas) se retrouvent dans le même
ordre parmi les 210 PC du tour de 462 cycles (54 cas), après retrait de
4 au PC de sonde de la référence. Les 15 pas supplémentaires sont liés
aux branchements groupés. Le chemin de 414 cycles passe par `06007110`
au lieu de rejoindre directement `060071ea` après le branchement.

Le tour de 388 cycles lit trois fois un octet (`6310`, `mov.b @r1,r3`
à `06007208`). Deepeel facture 3 × 25 cycles. Dans la référence, les
attentes apparaissent à `pc0=06007210` et coûtent 51, 49 et 49 cycles.
Dans `scu.inc`, la lecture du bus B déclenche deux accès de 16 bits,
chacun à 24 cycles pour le SCSP. L’option ajoute 24 cycles par lecture
d’un octet en RAM son et dans les registres SCSP. Le tour passe ainsi à
460 cycles (55 cas à la trame 770), à deux cycles de la référence.
Les sorties longues sont également concernées. Par exemple, le tour
de 3 400 cycles à la trame 755 contient 31 lectures de 25 cycles.

**Limite de l’essai.** Appliquer 48 cycles à toutes les largeurs en RAM
son décale le premier Play `0096` de 230 à 401 dès le BIOS. L’option
garde donc le coût antérieur des lectures de 16 et 32 bits. Elle est
désactivée par défaut. Les tests `saturn_sound_byte_0` et
`saturn_sound_byte_1` couvrent les trois largeurs.

Le binaire reconstruit dans `build-nolto` reproduit le tick à 907
(`clock=409374890`) sans sonde INSTR. Les 22 tests Saturn passent.

**Suite.** Mesurer les attentes entre le second `4ddf` et `1d8f`
(41 trames contre 44), puis de `0b2e` au tick (35 contre 37).
Sur le premier intervalle, la commande `11ff` arrive à +1 chez deepeel
et à +2 chez Saturnus. Aucune commande `6100` ne suit avant `1d8f`.
L’intervalle `1d8f → 02ea` dure désormais deux trames de trop (51 contre
49), ce qui compense une partie de l’avance.

#### Reprise — écriture différée en RAM son (14 déc.)

**État de reprise.** Utiliser [m0boy `1efe7e3`](https://github.com/r043v/m0boy/commit/1efe7e3)
ou une révision ultérieure et reconstruire deepeel. La structure
`SaturnState` contient désormais l'échéance de l'écriture. Repartir du
BIOS pour comparer les deux modes. Avec `DEEPEEL_SAT_SOUND_WRITE=1`,
le tick arrive à 900 au lieu de 895, encore **12 trames avant Saturnus**.
La synchronisation du film entier reste à vérifier.

**Origine des 13 cycles identifiée.** Sur la trame 530 du film 3810M,
en découpant les traces `instr` entre deux passages à `pc0=06007050`
chez Saturnus et `pc0=0600704c` chez deepeel, le tour dominant coûte
64 cycles (3 424 occurrences) et 51 cycles (4 621 occurrences).
Le PC de la référence est ici en avance de **4 octets**. Deepeel regroupe
les instructions de branchement et leurs instructions de délai.
Le calcul `cycles + owed` inclut déjà les cycles en attente.

Dans la référence, relever `CPU[0].timestamp`, `SH7095_mem_timestamp`
et `CPU[0].R[2]` avant `Step` dans `ss.cpp` donne ce tour :

| PC de la sonde Saturnus | CPU | Bus | Opération |
|---|---:|---:|---|
| `06007074` | 5341 | 5341 | `mov.b r3,@r2` à `25a0bce0` (RAM son) |
| `06007076` | 5342 | 5361 | Le CPU continue pendant l'écriture |
| `0600707e` | 5347 | 5361 | Écriture WRAM dans le délai de `bt/s` |
| `06007080` | 5348 | 5364 | `bra` prend 15 cycles |
| `06007084` | 5363 | 5364 | Instruction de délai du `bra` |

La valeur `05a0e666` observée précédemment appartient à la RAM son,
et l'accès décisif du tour mesuré est **une écriture**. Dans Saturnus,
`scu.inc` facture 19 cycles au bus pour cette écriture. `MemWriteRT`
reporte la fin de l'écriture précédente dans `MA_until` et `FetchIF`
synchronise le CPU. Ajouter directement 19 cycles au CPU supprime le
recouvrement et perturbe le BIOS.

**Essai facultatif** avec `DEEPEEL_SAT_SOUND_WRITE=1` au rejeu TAS.
Le SH-2 maître mémorise dans l'état de la machine la fin prévue de
l'écriture en RAM son. Au prochain store, il attend seulement le temps
restant, en tenant compte de la position de l'instruction de délai.
C'est une approximation de Saturnus, limitée au maître hors DMAC,
sans simulation complète de la file du bus ni des caches. Le chemin par
défaut reste inchangé.

Sur 3810M avec BIOS US et seek Saturnus, le tour dominant de la trame
530 dure **64 cycles** (3 114 occurrences avec l'option). Le second
chemin fréquent dure **74 cycles** contre **78** dans la référence.
Les attentes sont imputées à l'instruction groupée `06007078` dans
deepeel, un pas plus tôt que dans Saturnus.

| Play | Par défaut | Écriture différée | Saturnus |
|---|---:|---:|---:|
| `0096` | 230 | 230 | 231 |
| `12c7` | 524 | 524 | 524 |
| `1372` | 606 | 612 | 619 |
| `0b16` | 630 | 637 | 644 |
| `0253` | 657 | 663 | 679 |
| `12bb` | 669 | 675 | 693 |
| `4ddf` | 682 | 690 | 706 |
| `4ddf ff80` | 707 | 707 | 708 |
| `1d8f` | 747 | 747 | 752 |
| `02ea` | 788 | 792 | 801 |
| `0263` | 804 | 809 | 818 |
| `0b2e` | 861 | 865 | 875 |

À sondes identiques, l'écriture de `060d28e0` à `060d2880` par
`0600d0b0` (PR `06044e7e`) passe de 895 à **900** (référence 912).
La remontée de TVMD.DISP passe de 906 à **911**. Ce dernier repère
est celui de la sonde `TVMD`, à distinguer du début d'initialisation
à 902 cité plus bas. L'avance au tick reste de **12 trames**.

Reproduction depuis `output/nights`, avec `mode=0` pour le témoin :

```sh
mode=1
DEEPEEL_TASDB=$PWD/../../build/tasdb DEEPEEL_SAT_SOUND_WRITE=$mode \
  SATURN_CD_LOG=1 DEEPEEL_SAT_TVMD=1 DEEPEEL_SAT_WATCHW=060d2880:4 \
  ../../build-nolto/deepeel saturn explore *.cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-no-image --dsy-frames 932 2>sound-$mode.log
grep -E '^cd#.* 1080 |^wwatch |^tvmd ' sound-$mode.log
```

Pour isoler la boucle, remplacer les deux sondes TVMD et WATCHW par
`DEEPEEL_SAT_INSTR=530:0600704c:060070b6`. Le test
`saturn_sound_write` vérifie le coût avec et sans vidage entre les pas.
Contrôle dans `build-nolto` : **20 tests Saturn sur 20 réussis**.

**Chemin long** — Après correction du décalage de PC et regroupement
des instructions de délai, les 4 cycles manquants se répartissent entre
`06007078..06007080` (16 contre 17) et `0600709e..060070ac` (11 contre
14). Dans cette seconde plage, Saturnus passe 3 cycles à chacun des PC
de sonde `060070a4`, `060070a8` et `060070ac`. Vérifier les dépendances
mémoire de ces trois pas et la sérialisation des écritures WRAM.

#### Reprise — localisation des 12 trames (14 déc.)

Le rejeu Saturnus jusqu’à 932 avec BIOS US et `ref.pad` (21 gaps en
tête) confirme le tick à 912. Avec `DEEPEEL_SAT_SOUND_WRITE=1`, deepeel
a déjà 5 trames d’avance à `1d8f`. Voici les durées entre commandes
`1080`, puis jusqu’à l’écriture du tick. Les deux dernières colonnes
indiquent les trames de la première et de la dernière commande `6100`
relativement au Play, avec l’option puis chez Saturnus.

| Intervalle | Défaut | Option | Saturnus | Lectures option | Lectures Saturnus |
|---|---:|---:|---:|---:|---:|
| `1d8f → 02ea` | 41 | 45 | 49 | +3…44 | +3…47 |
| `02ea → 0263` | 16 | 17 | 17 | +3…15 | +3…15 |
| `0263 → 0b2e` | 57 | 56 | 57 | +2…56 | +3…56 |
| `0b2e → tick` | 34 | 35 | 37 | +3…33 | +3…34 |

L’avance passe donc de 5 à 9, 9, 10 puis 12 trames. Sur `1d8f`, les
deux traces demandent les mêmes 78 secteurs en 23 lectures. La sixième
lecture arrive à +9 dans les deux cas, la septième à +12 contre +13
et la huitième à +17 contre +19. Sur `0263`, les 135 secteurs sont
répartis en 69 lectures contre 66. Comparer les cumuls de secteurs
avant d’apparier les commandes par rang.

La boucle de la trame 530 reste active. En comptant les trames entières
du Play `1d8f` inclus au tick exclu, on trouve **351 914 passages de
chaque côté**. Les frontières de trame découpent les lots différemment
(95 497 contre 96 069 avant `02ea`). Chez Saturnus, entre 752 et 800
inclus, les deux écarts les plus fréquents entre passages dans une
même trame sont 64 cycles (67 398 fois) et 78 (6 635 fois).
Les seuls quatre cycles du chemin long sur ces 6 635 tours représentent
26 540 cycles, bien moins qu’une trame. Leur correction seule ne
suffirait donc pas à expliquer les quatre trames de cet intervalle.

**Reproduction.** Ajouter à la commande deepeel ci-dessus
`DEEPEEL_SAT_PCHIT=0600704c DEEPEEL_SAT_PCHIT_FROM=740 DEEPEEL_SAT_PCHIT_TO=915`.
Côté harnais local Saturnus, utiliser `DP_REF_FRAMES=932 DP_REF_CDLOG=1
REF_WATCHW=060d2880:4` avec `ref.pad`, puis compter les passages au PC
de sonde `06007052` avec la sonde expérimentale `REF_LOOPTS=1`.
Depuis la racine, `python3 tools/saturn_cd_intervals.py --reads
output/nights/sound-1.log output/nights/ref.log` affiche les durées
jusqu’au Play suivant et, pour chaque trame relative, les tailles des
lectures. Le dernier intervalle se termine au tick, à relever séparément
avec WATCHW (PR `06044e7e`).

Avec `DEEPEEL_SAT_PCHIT_TRACE=1`, comparer les différences de `clock`
entre passages successifs **dans une même trame** (747…791), et de
`t` côté Saturnus (752…800). Les deux Play restent à 747 et 792.

| Cycles entre passages | Nombre deepeel | Nombre Saturnus | Cycles cumulés deepeel | Cycles cumulés Saturnus |
|---|---:|---:|---:|---:|
| < 100 | 83 419 | 83 732 | 5 443 516 | 5 538 082 |
| 100…599 | 7 892 | 7 788 | 3 102 329 | 3 538 879 |
| 600…1 999 | 3 366 | 3 515 | 3 175 564 | 3 646 140 |
| ≥ 2 000 | 779 | 989 | 5 900 761 | 7 543 615 |

Les intervalles de 100 à 599 cycles durent en moyenne 393 cycles
contre 454. Deepeel en compte 6 801 sous 400 cycles, Saturnus aucun
dans la plage 100…399. Les intervalles peuvent inclure des sorties de
boucle. Les passages à cheval sur deux trames et les temps avant le
premier ou après le dernier passage sont exclus. On ne peut donc pas
additionner les écarts de ce tableau pour déduire le retard total.

**Suite.** Comparer les instructions entre deux passages espacés de
388 cycles chez deepeel (1 854 cas) et les chemins de 414 ou 462 cycles
chez Saturnus. Vérifier la suite de PC avant d’apparier les chemins,
puis examiner les sorties de boucle au-delà de 2 000 cycles.

#### Reprise — seek : modèle matériel dans m0boy, horloge Saturnus en compatibilité TAS (14 déc.)

Deux choses distinctes étaient mélangées dans le même correctif. La règle de
rangement est désormais explicite : **une vraie correction matérielle remonte
dans m0boy ; ce qui ne sert qu'à reproduire le film remonte dans un patch de
compatibilité pour le TAS** (côté deepeel, au moment du replay).

**Modèle matériel (m0boy, par défaut).** Les specs Sega donnent, pour un seek
de 1/3 de course (15:00:00 → 35:00:00, soit 20 min = 90 000 secteurs à
75 secteurs/s), un temps d'accès moyen **≤ 500 ms à double vitesse** (Sega
Saturn Overview Manual §3.6, tableau 3.10 ; le Developer's Manual donne
400 ms). `seek_time()` modélise donc la course du pickup comme linéaire sur
cette course, plafonnée à 500 ms, avec un plancher d'une trame pour un
déplacement nul (resynchronisation du servo). C'est une **borne documentée**,
pas une courbe mesurée : un seek de 15 000 secteurs vaut ~5 trames.

**Horloge Saturnus (patch de compatibilité TAS).** Le film 3810M a été
enregistré sur BizHawk/Saturnus ; sa chronologie CD est donc celle de
`cdb.cpp`, pas celle du matériel. `saturn_cd_set_reference_seek()` sélectionne
à la lecture du film :

```
256000                      // StartSeek
+ 2 * (44100 * 256) / 150   // SEEK_START, stabilisation
+ abs(delta) * (44100 * 256) / 300000 / 2   // course, ~18,8 horloges/secteur
```

soit **~1,66 M cycles (3,7 trames)** pour le premier `4ddf` (`12c7 → 4ddf`,
15 128 secteurs), au lieu des ~5 trames du modèle matériel. Sans ce mode, le
jeu restait dans sa boucle d'attente de `SEEK` (`CR1=0400`) et n'atteignait
pas la commande suivante : c'est bien un accord avec l'émulateur de
référence, pas une mesure de drive. `DEEPEEL_SAT_CD_SEEK=hardware|saturnus`
force l'un ou l'autre pour un essai.

**Conséquence mesurée (film 3810M intact, BIOS US, sans PADLATCH, mode
Saturnus) :**

- Le **second Play `4ddf ff80 0113` est émis**, à la trame **707**
  (référence : 708, deux trames après le premier Play). C'était le verrou
  décrit dans les reprises précédentes ; il a disparu sans forcer aucun
  drapeau.
- Le premier `4ddf` part à 682 (référence 706), la séquence CD complète est
  désormais en avance et non plus en retard.

| Play (FAD, secteurs) | Référence | Deepeel |
|---|---:|---:|
| `0096` (16) | 231 | 230 |
| `00a6` (1) | 494 | 492 |
| `00aa` (5) | 498 | 497 |
| `12bb` (12) | 504 | 503 |
| `12c7` (171) | 524 | 524 |
| `1372` (25) | 619 | 606 |
| `0b16` (16) | 644 | 630 |
| `0253` (16) | 679 | 657 |
| `12bb` (12) | 693 | 669 |
| `4ddf` (315) | 706 | 682 |
| `4ddf ff80` (repeat) | 708 | 707 |
| `1d8f` (78) | 752 | 747 |

- **Initialisation d'affichage : trame 902** (référence 918) au lieu de
  **1195**. Tick de tâches (`060d2880`) : **895** (référence 912) au lieu de
  1199. L'écart passe de **+277 trames** à **−16 trames**.
- HIRQ/CR1 : plus de blocage dans `SEEK` ; le jeu enchaîne le second Play puis
  `Pause` (`11ff`) comme la référence.

**Instrumentation du flux `12c7` (14 déc.).** Le drive n'est pas le goulet :
côté référence, les 171 secteurs sont livrés de la trame **527 à 595**
(**2,48 secteurs/trame**, soit 150 secteurs/s), exactement le débit de
deepeel. Le jeu, lui, met **95 trames** (524→619) contre **82** chez deepeel
(524→606) : c'est bien le **temps CPU par secteur** qui diffère.

La boucle chaude de cette phase est `06007052`–`060070b6` (PC référence ;
`0600704c` chez deepeel, qui pointe l'instruction courante et non la
suivante) : elle traite une petite structure en WRAM haute (`060671a4`,
`060671b8`, `060671bd`) et lit un registre SCSP (`05a0e666`) à chaque tour.
Mesure `REF_LOOPTS` / `DEEPEEL_SAT_LOOPTS` : **64 cycles par tour** chez la
référence, **51** chez deepeel.

Correctif matériel (m0boy `be52b0a`) : la lecture SCSP paie ses **24 cycles**
d'attente A/B-bus, comme les autres cibles lentes. Effet mesuré : init
d'affichage 896 → **902**, tick 890 → **895**, `1372` 598 → **606**. Le prix
d'**écriture** SCSP (19 cycles chez Saturnus) n'est pas appliqué : sur ce
driver sonore il fait basculer la séquence de boot de 230 à 403 trames, ce qui
montre un écart de modèle plus profond que la seule attente de bus. Les valeurs
intermédiaires (7, 9, 10) rapprochent encore (`1372` 613–616, init 910–914)
mais de façon non monotone (11 casse le boot) : ce ne serait pas un modèle,
seulement un ajustement. Ce qui reste à faire est donc de comprendre cette
divergence CPU/ordonnanceur, pas de régler un curseur.

**Sondes instruction par instruction (ajoutées, travail en pause).**
`REF_INSTR` (référence) et `DEEPEEL_SAT_INSTR=TRAME:PC_MIN:PC_MAX` (deepeel)
journalisent `pc0 pc1 d=<cycles>` pour chaque instruction d'une plage. Premier
relevé sur la trame 530, boucle `0600704c`–`060070b2` : les opcodes coûtent
**1 à 3 cycles** pièce dans le delta mesuré, et l'écart de **13 cycles par
tour** n'apparaît pas dans ces deltas. Il est donc dans les temps d'attente
mémoire (`extra_cycles`) et leur vidage (`owed`)/l'ordonnancement, pas dans le
tableau d'opcodes. La prochaine reprise doit instrumenter ce vidage, puis
décider si la correction est matérielle (m0boy) ou une compensation de replay
(couche TAS).

**Reste : ~16 trames d'avance**, créées pendant `12c7`, à traiter côté CPU
(boucle `060070xx`, accès WRAM haute/SCSP) et non côté seek ni drive. Le
second Play reste à sa place (707 contre 708).

**Contrôles.** `ctest --test-dir build-nolto -R saturn` : **19/19**.

#### Reprise — DMAC minuté et statut SEEK : la séquence CD rejoint la référence (13 déc., nuit)

Le prototype de DMAC minuté retiré plus bas est **réappliqué**, avec le prix
de bus de Saturnus par accès (`ss.cpp`/`scu.inc` : 6 cycles pour lire la WRAM
haute, 3 pour l'y écrire, 5 pour écrire la VDP2, 7 pour la WRAM basse, 8 pour
le BIOS/la sauvegarde, 13 pour la SCSP). Un transfert avance d'une unité par
`coût(source) + coût(destination)` cycles de bus, piloté par
`saturn_dmac_advance` depuis `saturn_devices_tick` : le CPU continue, `CHCR`
reste `DE=1 TE=0` jusqu'à la dernière unité, `TCR`, `SAR` et `DAR` suivent,
puis `TE` est posé et `IE` demande l'interruption. Le bloc de 262 144 mots
`0604ca00 → 25e00000` (`CHCR=4601`) coûte donc 11 cycles par mot, soit
**2 883 584 cycles (~6,4 trames)**. `tests/test_saturn_dmac` vérifie le coût
unitaire, la copie partielle avant 18 cycles, puis `TE` et l'IRQ.

Second correctif, CD : un `Play` qui cherche rend le statut **SEEK** (0x04)
pendant le déplacement, comme `STATUS_SEEK` de Saturnus, et non BUSY. Le jeu
lit ce statut immédiatement après la commande ; `tests/test_saturn_cd` et
`saturn_mode2` attendent désormais `0x0400`.

**Mesure (BIOS US, film 3810M intact, sans PADLATCH ni changement de vitesse).**
Séquence des `1080` (`SATURN_CD_LOG` côté deepeel, `DP_REF_CDLOG` côté
référence `imgref12k_new` avec `ref.pad`) :

| Play (FAD, secteurs) | Référence | Deepeel | Écart |
|---|---:|---:|---:|
| `0096` (16) | 231 | 234 | +3 |
| `00a6` (1) | 494 | 492 | −2 |
| `00aa` (5) | 498 | 501 | +3 |
| `12bb` (12) | 504 | 512 | +8 |
| `12c7` (171) | 524 | 538 | +14 |
| `1372` (25) | 619 | 616 | −3 |
| `0b16` (16) | 644 | 643 | −1 |
| `0253` (16) | 679 | 673 | −6 |
| `12bb` (12) | 693 | 690 | −3 |
| `4ddf` (315) | 706 | 707 | +1 |

Le décalage de ~150 trames des lectures CD a disparu. Les réponses de statut
au premier `4ddf` sont identiques (`CR1=0400`, `CR2=4102`, `CR3=0100`,
`CR4=4ddf`).

**Reste : le second Play `4ddf ff80 0113` n'est toujours pas émis.** La
référence l'envoie deux trames après le premier ; deepeel reste ensuite dans
la boucle d'attente de résultats CD (`0606f264`, qui appelle `060683b2` et
compare `CR1`/`CR2` sur 100 tours) et enchaîne `52`/`53`, sans jamais écrire
`CR3=ff80`. L'écran d'affichage n'est donc initialisé qu'à la trame **1195**
(`06044ec8`) au lieu de 918, et le tick de tâches démarre à 1199 au lieu de
923. Le premier écran titre arrive vers 1250.

Mesures de la reprise (sondes sans effet sur le timing pour `CDRR`) :

- La porte logique du module est en `0606e572` : `0606f046(0x0400)` teste
  **HIRQ.SCDQ**. Si le drapeau est là, `0606e57c` appelle `060681d6(0xfbff)`
  qui l'efface, puis lit le callback du module en `+304` (nul des deux côtés)
  et entre dans la boucle des 8 emplacements. **Forcer SCDQ au Play ne
  déclenche pas le second Play** : ce n'est donc pas la seule condition.
- L'état du module (`*06070c9c = 06066284`) porte un tableau d'emplacements :
  `+0` et `+1` passent à 1 par `0606dcc6` (allocation) et reviennent à 0 par
  `0606dd54` (libération). Référence : alloués à 706, **libérés à 708 et
  710**. Deepeel : alloués à 707, **jamais libérés jusqu'à 715**. La
  libération (`0606dcde`) n'a lieu que si `0606e0f4` rend 1, c'est-à-dire si
  l'indice de commande active `+0x33c` **n'est pas** l'emplacement testé.
  Deepeel reste donc bloqué avec une commande active sur l'emplacement 0.
- Le champ `+304` lu par `0606e586` est nul des deux côtés ; ce n'est pas lui
  qui décide. L'index actif `+0x33c` et le drapeau `+0x338` sont écrits par
  `0606e0d0`/`0606e0d6`/`0606eb0e`/`0606eb9e` ; la séquence de la référence
  (pose/effacement à 706, 708 et 710) est identique en forme à celle de
  deepeel (704, 707), mais la nôtre ne se referme pas.
- **La requête du Play n'est jamais détruite.** L'objet `06066e18` contient
  la commande exacte (`45 … 4ddf … 013b`). Son mot d'état `+0` passe à 1 au
  Play par `0606bc08` (appelant `pr=06068f3a`) : trame 706 chez la référence,
  707 chez deepeel. La référence le remet à 0 par le chemin de libération
  `0606af44 → 0606c218 → 0606bc0e` à la trame **708** ; deepeel ne le détruit
  **jamais** (dernière destruction à 704, pour la requête précédente). C'est
  le verrou exact : tant que la requête Play reste « envoyée », son
  emplacement reste alloué et le flux suivant (second Play) ne démarre pas.
  Le test de `0606e572` (`HIRQ & 0x0400`) est en amont de cette libération
  mais n'en est pas la cause unique.
- `CR1` relu par le jeu (`DEEPEEL_SAT_CDRR`, même format que `REF_CDRR`) :
  référence 708 `0400 0000`, 710 `0400 0000 2000` ; deepeel 708
  `0000 2000 0000`, 709 `0000 0400`. Notre `Play` part une trame plus tard
  (707 contre 706), donc le passage SEEK arrive à 709 au lieu de 708.
- HIRQ relu à la trame 708 : la référence rend **continûment `0x0fc1`**,
  deepeel alterne `0x0bc0`/`0x0bc1` ; seul le bit `SCDQ` (`0x0400`) diffère.
  Un essai de réarmement de SCDQ à chaque effacement (rapport Q toutes les
  42 480 horloges) fait réapparaître des lectures `0x0fc0`/`0x0fc1` mais **ne
  déclenche pas** le second Play : essai retiré, ce n'est pas le seul verrou.
- Le compteur de partition `0x51` se vide plus vite chez deepeel
  (`0x0b` à 601 contre `0x1f` chez la référence), ce qui décale les commandes
  intermédiaires : `0253` 673 contre 679, `12bb` 690 contre 693, puis `4ddf`
  707 contre 706. Aligner le remplissage/retrait du tampon (et donc la trame
  du premier `4ddf`) est la piste la plus directe pour que le statut SEEK
  tombe à la trame 708, quand le jeu émet le second Play.

Le statut CD suit de nouveau `StartSeek` : **BUSY** au démarrage du pickup,
puis **SEEK** pendant le déplacement (le modèle précédent rendait SEEK tout
de suite). `tests/test_saturn_cd` et `saturn_mode2` attendent `0x0000` juste
après le Play.

**Contrôles.** `ctest --test-dir build-nolto -R saturn` : **19/19**.
`tests/saturn_240p_info.py` : transfert exact, « info: exact match at frames
1649 and 1650 » (le DMAC minuté ne dégrade pas le démarrage 240p).

#### Reprise — le SMPC échantillonne les ports à la commande (13 déc., nuit)

**3810M reste désynchronisé au choix du journal**, mais le pad décodé tombe
maintenant sur les mêmes trames que la référence.

##### Correctif

`saturn_devices.c` lisait `pad[]`/`pad3d_axes` au moment de **publier** le
rapport, à la fin du balayage. `smpc.cpp` de Saturnus appelle `InputCallback`
quand la commande INTBACK **s'exécute** (`InputLagged`), puis balaie les ports
au VBlank suivant. La correction capture donc l'échantillon dans
`smpc_command` (`state.intback_latch[]`, `intback_latch3d`,
`intback_latch_axes`) et `smpc_peripherals` publie cet échantillon. Le délai
`JR_WAIT(!vb)` reste conditionnel : une commande lancée en affichage actif
balaie tout de suite, une commande lancée en VBlank attend la fin du VBlank.
Le test `saturn_pad` garde ses durées ; il vérifie en plus qu'un appui posé
après la commande ne change pas le rapport en cours. `SaturnState` gagne
sept octets (`intback_latch`), donc les captures d'état antérieures ne se
rechargent pas.

##### Mesure (BIOS US, film 3810M intact, sans PADLATCH)

Écritures de `06047f1e` par `06047ece` (décodage du jeu), relevées avec
`DEEPEEL_SAT_WATCHW=6047f1e:2` ; côté référence, sonde `REF_PADWATCH=1` dans
`BusRW` (`ss.cpp`). Tramés des deux côtés.

| Écriture | Référence | Avant | Après |
|---|---:|---:|---:|
| `0040` (A) | 1299 | 1298 | 1299 |
| `0080` (Start) | 1302 | 1300 | 1301 |
| `0040` (A) | 1303 | 1302 | 1303 |

L'appui A suit donc la référence ; Start reste une trame tôt. La note
antérieure « le pad arrive une trame trop tard » venait de l'échantillonnage
à la publication, qui décalait le rapport quand le balayage franchissait la
frontière de trame.

##### Contrôles

- `ctest --test-dir build-nolto -R saturn` : **19/19**.
- `tests/saturn_240p_info.py` : égalité exacte aux trames 1649 et 1650.
- Balayage `bars` (14 appuis R espacés de 65 trames, `--series 530 1440
  --step 65`) : **15/15 états identiques octet pour octet** à Ymir.

##### Reste : le démarrage du menu et l'attente DMAC de 06044ec0

Sonde ajoutée au harnais de référence (`ss.cpp`/`sh7095.inc`, non versionnés) :
`REF_PCHIT=PC[,PC...]` (`PC - 4`, comme la doc), `REF_PCHIT_FROM/_TO`,
`REF_PCHIT_TRACE=1`, et `REF_HIST=FROM:TO` qui imprime les huit seaux de
16 octets les plus exécutés de chaque trame. Ils donnent la même vue que
`DEEPEEL_SAT_PCHIT`/`PCHIT_FETCH`.

Relevé des deux côtés, BIOS US, film intact :

| Événement | Référence | Deepeel |
|---|---:|---:|
| dernier accès au pilote CD `0606837c` | 910 | 909 |
| init d'affichage `06044ec8` | 918 | 910 |
| premier tick du processeur de tâches `060451c2` | 923 | 913 |
| attente BIOS `06004bde` | 923 | 914 |

La référence passe six trames (912 à 917) dans la boucle
`06044ec0..c6` : `mov.l @(12,r1),r0 ; and #3,r0 ; cmp/eq #1,r0 ; bt`,
avec `r1 = FFFFFF80`, donc `CHCR0` (`FFFFFF8C`). Elle boucle **tant que**
`(CHCR0 & 3) == 1`, c'est-à-dire tant que le DMA embarqué du SH-2 est en
cours (DE=1, TE=0). Le relevé `DEEPEEL_SAT_DMALOG` donne la trame 910 :
`ch0 sar=06044f74 dar=25e00000 tcr=040000 chcr=4601`, soit 262 144 unités
de 2 octets (remplissage VRAM). `waterbox/ss/sh7095.inc` facture six cycles
au read et trois au write (`SH2DMAHax`), donc 9 cycles par unité :
**2 359 296 cycles, environ 5,2 trames**. Notre cœur déplace le bloc d'un
coup : `CHCR` n'est jamais vu en cours, la boucle est sautée et l'init
d'affichage part huit trames trop tôt.

**Prototype essayé puis retiré.** Un DMAC minuté a été écrit dans
`sh2.c` (`dmac_begin`/`dmac_done_at`, `TE` posé à l'échéance, `DE` conservé,
sondage à la lecture de `CHCR` et depuis `saturn_devices_tick`) avec
`tests/test_saturn_dmac.c` mis à jour (CHCR en cours, copie refusée avant
la 36ᵉ cycle, puis TE et IRQ). Les 19 tests Saturn passent. Sur 3810M, les
lectures CD se rapprochent de la référence (`0xb16` 637→642 contre 647 ;
`0x0253` 668→673 contre 682 ; `0x4ddf` 702→707 contre 710), mais la suite
se bloque : le titre n'arrive plus qu'à ~1 250 au lieu de 1 000.

**Le blocage n'est pas un drainage de partition.** Le relevé `SATURN_CD_LOG`
des deux constructions montre que `0x51` (Get Sector Number) rend déjà
`CR4 = 0000` de la trame 843 à 911 : la partition est vide, il n'y a rien à
vider. La dernière vraie commande avant l'attente est `0x62` (Delete
Sector) à la trame 842, réponse `CR4 = 4f1a`. Ensuite le jeu ne fait que
`0x51` et `0x00` (Get Status) via `0606837c` ; les réponses Get Status sont
identiques dans les deux constructions (`0180`, disque en pause) jusqu'à
909. C'est la boucle d'attente `06068368` (`mov.w @r11,r6` sur HIRQ,
`tst` avec r4) qui dure : masque `CMOK` (1) puis `ESEL` (0x40), avec
`r12 = 0x200` (EFLS), `r11 = 0x400` (SCDQ) et HIRQ constant `0x0bd5`.
Sans DMAC minuté elle rend la main à la trame 910 (init d'affichage) ;
avec, elle continue bien plus tard. Le facteur exact reste à dater : c'est
la sortie de cette boucle qu'il faut comparer, pas le compteur `0x51`.

**Sortie de la boucle d'attente mesurée.** `DEEPEEL_SAT_WATCHPC=6068394`
(`rts` de la routine `06068368`) donne, trames 905 à 915, **`r12 = 0` pour
les 2 983 retours** des deux constructions : la boucle sort en **succès**,
jamais par expiration, et `pr = 06068326` partout. Ce n'est donc pas une
attente bloquée. Le « pic » `0606837c` (≈1 400 tours/trame contre 130)
compte les **itérations internes** du poll HIRQ (≈5 par appel, le temps que
le bloc CD publie le drapeau), pas des appels en échec ; la construction à
DMAC minuté appelle simplement le pilote CD cinq à dix fois plus souvent
par trame, parce que le jeu est dans une **autre phase** — les lectures CD
ont été décalées dès 642/673. Le candidat DRDY (`0606f492`) n'apparaît plus
dans cette fenêtre.

Prochaine étape : dater la phase atteinte de part et d'autre (lire la valeur
de `0x060ffc0c` et le compteur de tâches aux trames 840–915 dans les deux
constructions), puis réappliquer le DMAC minuté (9 cycles par unité, `TE` à
la fin, `DE` conservé) et refaire le relevé 900–923. Ne pas garder le
transfert instantané comme état final.

**Fait depuis** (voir la reprise en tête de fichier) : le DMAC minuté est
réappliqué avec le coût réel par région (11 cycles par mot pour
`0604ca00 → 25e00000`, et non 9), et le statut CD `SEEK` est corrigé. La
séquence CD rejoint la référence à ±14 trames ; le second Play `4ddf ff80`
reste absent et décale l'initialisation d'affichage à 1195.

##### Reste : la chaîne du journal a une trame de retard

Avec le même bios et le même film, les écritures `ctx` (`060cb000`) suivent
la même séquence que la référence, décalée d'une trame à partir du
constructeur :

| Événement | Référence | Deepeel |
|---|---:|---:|
| `ctx+0c=0x20`, constructeur `06049190` | 1301 | 1302 |
| `ctx+0c=0x41`, gestionnaire `0604936c` | 1302 | 1303 |
| `ctx+6=1`, confirmateur `06049488` | 1303 | absent à 1303 |
| préparation `0604a4b8` (`ctx+0d=1`) | 1300 | 1301 |

Le compteur de ticks `060ffc0c` (GBR+0x0c, incrémenté par `060451c2`) vaut
`0x78` chez la référence et `0x84` chez deepeel à la trame 1300 (`0x82`
contre `0x8e` à 1310). Le relevé des écritures de `060ffc0c` (`REF_GBRWATCH`
côté référence, `DEEPEEL_SAT_WATCHW=060ffc0c:4` côté deepeel) situe l'écart :
le processeur de tâches ne tourne pas avant la trame **913 chez deepeel** et
avant la trame **923 chez la référence**. Ensuite les deux cadences sont
identiques (deux ticks une trame, zéro la suivante) : les 10 ticks d'avance
sont donc acquis d'un bloc au démarrage du menu, pas progressivement. Cela
recoupe le décalage de démarrage déjà mesuré sur les commandes CD (0x0b16 :
référence 644, deepeel 630).

**Les deux « sites d'appel » sont deux entrées du même pompage.** Le
désassemblage du code à la trame 1301 (dump `06000000:100000`) donne :

```
06045140  c06d  mov.b r0,@(109,gbr)     ; GBR = 060ffc00
06045142  e000  mov #0,r0
06045144  c06e  mov.b r0,@(110,gbr)     ; [GBR+6e] = 0
06045146  b019  bsr 0604517c            ; tick A (toujours)
0604514a  ...   deux jsr intermédiaires
06045156  c46e  mov.b @(110,gbr),r0
06045158  2008  tst r0,r0
0604515a  8b03  bf 06045164
0604515c  e001  mov #1,r0
0604515e  c06e  mov.b r0,@(110,gbr)     ; [GBR+6e] = 1
06045160  b00c  bsr 0604517c            ; tick B (conditionnel)
```

`0604517c` appelle le processeur `060451c2`. C'est donc un **pompage à deux
entrées** sélectionnées par l'octet `GBR+0x6e` (`060ffc6e`) ; la référence
n'en exécute qu'une par trame (`REF_PCHIT` : `0604514a=1` une trame,
`06045164=1` la suivante), deepeel exécute **les deux dans la même trame**
puis aucune la suivante (relevé des deux `bsr` + `pctrace`).

Écritures de `060ffc6e` chez deepeel (`DEEPEEL_SAT_WATCHW=060ffc6e:1`) :

| Trame | écritures |
|---:|---|
| 1294 | `0` (entrée A, pompage seul) |
| 1296 | `1` seulement (aucune entrée A) |
| 1297 | `0` puis `1` (A **et** B) |
| 1299, 1301, 1303, 1305 | `0` puis `1` (A **et** B) |

**Mesure simultanée (même rejeu) des deux compteurs.** `REF_GBRWATCH` élargi
à `060ffc00..060ffc80` et `REF_PCHIT` sur les deux entrées, plus
`DEEPEEL_SAT_WATCHW=060ffc6d:4` côté deepeel :

| Trame | Référence : `4a`/`64`/`c6`, écritures `6d`,`6e` | Deepeel : idem |
|---:|---|---|
| 1299 | 2/1/3 ; `6d=0`, `6e=0` puis `6e=1` | 1/1/2 ; `6d=1`, `6e=0` puis `6e=1` |
| 1300 | 0/1/1 ; **aucune** écriture `6d`/`6e` | 0/0/0 ; aucune |
| 1301 | 1/0/1 ; `6d=1`, `6e=0` puis `6e=1` | 1/1/2 ; `6d=2`, `6e=0` puis `6e=1` |
| 1302 | 0/1/1 ; aucune | 0/0/0 ; aucune |
| 1303 | 1/0/1 ; `6d=2`, `6e=0` puis `6e=1` | 1/1/2 ; `6d=3`, `6e=0` puis `6e=1` |

Corrections que ce relevé apporte :

- La référence fait **un appel au dispatcher par trame** après le
  rattrapage de 1299 (entrée `4a` une trame, `64` la suivante) ; deepeel fait
  **deux appels une trame, zéro la suivante**. Même moyenne, répartition
  différente — c'est le décalage d'une trame du journal.
- Sur les trames « `64` seul » de la référence, **aucune écriture de `6d` ni
  `6e`** : l'entrée B est atteinte par un **chemin direct** qui saute le bloc
  `06045134..0604515e` désassemblé plus haut. Le pompage complet (compteur
  `6d`, `6e=0`, A, `6e=1`, B) n'a donc lieu qu'une trame sur deux, des deux
  côtés ; `060ffc6d` s'incrémente une fois par deux trames chez les deux
  (référence 1299/1301/1303, deepeel 1297/1299/1301/1303). Le compteur `6d`
  n'est donc pas le tick.
- `060ffc6f` est remis à zéro chaque trame par le BIOS (`0600493a` côté
  référence, `06004936` côté deepeel, décalage de 4 octets).

**Mesure décisive : le runner de liste tourne chaque trame chez la référence.**
`REF_PCHIT=0600d20e` (PC-4) donne 18 à 19 exécutions de `0600d20a` par trame
dès 1300 (53 au rattrapage de 1299) ; côté deepeel (sans offset) il tourne
34 à 36 fois une trame sur deux. Le décalage d'une trame du journal vient
donc de là : un nœud mis en file après le dernier passage du runner attend
la trame suivante impaire.

**Phase du pompage mesurée.** Sonde `DEEPEEL_SAT_WATCHPC` enrichie de
`phase` et `clock` : chez deepeel la boucle `06045134` démarre à
`phase ≈ 391 690`, juste après le VBlank (384 384) ; chez la référence,
l'effacement de `060ffc6f` (`0600493a`) et le pompage se situent à
`t ≈ 428 000–434 000`, donc en fin de trame. **Essai « déclencheur seul » concluant à un échec.** `DEEPEEL_SAT_VBLANK_OFFSET`
ne déplace que le front VBlank IRQ (le balayage INTBACK et les échéances CD
utilisent `active_lines * LINE_CYCLES` sans cet offset). Avec `=42000`, les
phases mesurées rejoignent exactement la référence :

| Sonde | Sans offset | Offset 42000 | Référence |
|---|---:|---:|---:|
| effacement `GBR+6f`, `06004936` | ~385 500 | **427 480 – 427 648** | ~427 600 |
| pompage `06045134` | 391 690 | **433 729 – 433 830** | ~433 900 |

Le runner `0600d20a` tourne alors **chaque trame** (16 à 20 exécutions,
comme la référence), mais la chaîne ne se corrige pas : préparation et
constructeur à **1302**, gestionnaire à **1304**, toujours la saisie de nom
à la trame 1400. Le nœud est mis en file à 1300 (`ctx+2=ff`) et n'est
pourtant traité que deux trames plus tard, alors que le runner passe toutes
les trames. **La phase du déclencheur n'est donc pas la cause** ; c'est
l'ordre mise en file / balayage de la liste qu'il faut regarder (quelle
liste le runner parcourt à chaque appel, et à quel moment le nœud y entre).

Deux lectures restent possibles pour l'alternance des entrées :
soit une entrée directe en B (le jeu saute A), soit **le même couple A+B
coupé par la frontière de trame** (A en fin de trame N, B au début de N+1),
ce qui étiquetterait les deux appels dans deux trames différentes. Dans le
second cas, seul l'**écart de phase du pompage** par rapport à la frontière
sépare les deux moteurs, et c'est lui qu'il faut dater (phase de la boucle
`06045134` à chaque appel, des deux côtés).

Le correctif visé reste dans tous les cas : **un appel au dispatcher par
trame**, réparti comme la référence au lieu de deux appels groupés.

**Le défaut du journal se déduit du tick.** Le nœud de préparation est mis
en file à 1299 (`ctx+2=ff`) ; le runner ne le traite qu'à **1301** chez
deepeel, alors que la référence le traite à **1300** (un tick par trame).
Le champ `06047f1e` conserve ensuite `0080` (Start) pendant toute la trame
1302, où aucun décodeur ne tourne : un gestionnaire exécuté à 1302 verrait
Start et sélectionnerait « NIGHTS ». Chez deepeel il tourne à 1303 et lit
le `0040` que le décodeur vient d'écrire. **Aligner le tick de tâches sur
un par trame suffirait à ce point du journal.** Le processeur `060451c2`
est appelé deux fois certaines trames et zéro la suivante ; ses deux points
d'appel (`jsr` en `06045146` et `06045160`, PR relevés) restent à dater,
côté deepeel comme côté référence.

Prochaine mesure : relever, pour chaque appel du runner, la tête de liste
lue (`0600d20a`, listes à `060d28xx`/`060d18xx`) et dater l'insertion du
nœud `0604a4b8` (écriture du pointeur de file), trames 1299–1302, des deux
côtés. Objectif : savoir pourquoi le nœud inséré à 1299/1300 n'est pas vu
au passage suivant du runner. Ne pas ajouter de décalage au film.

##### Chaîne des listes : le nœud de préparation et sa fonction

Relevé `DEEPEEL_SAT_WATCHW`/`WATCHR` (base) et traversée des nœuds depuis le
dump `060d0000:2000` :

- descripteur de liste à `060fffb0` : tête en `+0`, queue en `+4` ;
- nœud de préparation **`060d1b60`**, en queue de la liste dont la tête est
  `060d0000` à la trame 1299 ;
- chaîne observée aux trames 1297–1298 :
  `060d1d40`(`0601e7c8`) → `060d1c80`(`06033142`) → `060d1c20`(`06047e5c`)
  → `060d1bc0`(`0604baac`) → **`060d1b60`**, dont la fonction en `+12` vaut
  d'abord `06048624` ;
- le nœud est **lié à la trame 1296** (`0600d0ec` : `060fffb4 ← 060d1b60`) ;
- sa fonction est **remplacée à la trame 1299** : `060d1b6c ← 0604a47a`
  (`060487c8`, PR `06048652`) puis `060d1b6c ← 0604a4b8` (`0604a49e`,
  PR `0604a498`) ; c'est donc la **registration du script de l'écran** qui
  arrive à 1299, pas la mise en file ;
- la trame 1301 réécrit `060d1b6c` avec `06049140` puis `06049204` (le nœud
  sert de script à étapes : préparation, puis constructeur).

Le nœud attend donc uniquement le **prochain passage du runner** après la
registration de 1299 : à 1301 chez deepeel (runner une trame sur deux), à
1300 chez la référence (runner chaque trame). C'est bien la cadence du
runner qui décale la chaîne d'une trame ; l'essai de phase seul la déplaçait
aussi en décalant la registration (`ctx+2=ff` à 1300 au lieu de 1299).

Prochaine étape : rendre le runner cadencé à une trame **sans** déplacer la
registration de 1299 (ni les attentes CD/BIOS/SMPC), puis vérifier
prepare 1300 / builder 1301 / gestionnaire 1302 lisant `0080`.

##### Sondes ajoutées

- `DEEPEEL_SAT_SMPCDBG=1` : chaque commande et chaque fin de commande SMPC
  avec trame, phase vidéo, horloge et pad échantillonné.
- `DEEPEEL_SAT_CDRR=1` : chaque lecture d'un registre du bloc CD
  (`cdrr f=… o=… v=… pc=…`), même format que `REF_CDRR` côté référence.
- `DEEPEEL_SAT_IRQTRACE=1` : chaque interruption acceptée (trame, CPU,
  source, vecteur, niveau, PC, phase).
- `DEEPEEL_SAT_PCHIT_FETCH` accepte 8 PC et imprime `maître/esclave` par PC.
- Côté référence, `REF_PCHIT`, `REF_PCHIT_FROM/_TO`, `REF_PCHIT_TRACE` et
  `REF_HIST` (harnais local `ss.cpp`/`sh7095.inc`). Les sondes `REF_PADR`,
  `REF_PADWATCH`, `REF_CTXW`, `REF_GBRWATCH`, `REF_LISTPC` et `REF_BRK`
  fonctionnent depuis que `ss.o` est recompilé avec `-DLSB_FIRST`.

##### Reconstruction du harnais de référence

La commande historique omet `-DLSB_FIRST` : sans lui, `ss.o` répond en
gros-boutiste sur une machine little-endian, `GetMemoryAreas` rend des zones
nulles et le BIOS reste sur le lecteur CD (image 330×240). Recompiler
`ss.o` ainsi, puis relier `imgref12k` :

```sh
cd output/nights/ref/waterbox/ss
g++ -c -O2 -DLSB_FIRST -std=gnu++11 -iquote . -I../emulibc -include defs.h \
  ss.cpp -o obj/ss.o
cd ../../..
g++ -pie -Wl,-Ttext-segment=0x36d00000000 -std=gnu++11 -O2 \
  -iquote ref/waterbox/ss -Iref/waterbox/emulibc -DLSB_FIRST \
  -include cstdio -include cstdarg -include cmath -include cstdint -include cstring \
  imgref12k.cpp $(find ref/waterbox/ss/obj -name '*.o' ! -name bizhawk.o) \
  -o imgref12k_new
```

#### Reprise — attente SF autour de BUP_Read (m0boy 477a85d)

**3810M reste désynchronisé au choix du journal.** Publication vérifiée
par `tasdb emu *.cue 69997 --id 3810M` (BizHawk 2.2.1). Les traces
ci-dessous décrivent les émulateurs. Les trames du tableau commencent à
**1** dans les trois colonnes. Rejeu sans PADLATCH ni décalage, CD normal.

| Événement | BizHawk | BIOS US | HLE us-1.00a |
|---|---:|---:|---:|
| Installation de 06047e5c par 06048000 | 1294 | 1294 | 1294 |
| Entrée de 06005834 | 1294 | 1294 | 1294 |
| SF libre avant RESDISA, 0600584c | 1295 | 1295 | 1295 |
| Retour de BUP_Read, 06005872 | 1296 | 1295 | 1295 |
| SF libre avant RESENAB, 0600587e | 1296 | 1295 | 1295 |
| Premier appel de 06047e5c | 1299 | 1296 | 1295 |

Le nœud varie selon l'allocation. Utiliser `DEEPEEL_SAT_WATCHVAL=6047e5c`
et `REF_WATCHVAL=6047e5c` avec **ref.pad** (21 gaps en tête). La référence
écrit à 060d18cc, les deux rejeux à 060d1c2c. Écarter la copie initiale à
06048064. Pour les deux attentes, reprendre la commande de rejeu avec
`DEEPEEL_SAT_PCHIT=6005834,600584c,6005872,600587e`,
`DEEPEEL_SAT_PCHIT_TRACE=1` et `DEEPEEL_SAT_WATCHW=10001f:1`.

Dans la référence, INTBACK part à 433669 à la trame 1294, puis le jeu
attend SF (20100063) de 448069 à 388277 de la trame suivante. Après
BUP_Read, il attend encore de 34089 à 388273 à 1296. Avec BIOS dans
deepeel, les deux attentes durent 69 217 et 55 cycles. Comparer ensuite
la fin du balayage optimisé avec la frontière vidéo. Dans le cœur local,
MidSync ne fait rien et Emulate appelle UpdateSMPCInput en début de trame.
Réserver directement 5 000 horloges avant VBlank décale 1d8f à 1026
avec BIOS (base 0). L'essai combinant les lignes de 427/455 points et la
conversion des durées SMPC et CD donne 0040 à 1301 avec BIOS et zéro à
1435 avec HLE. Aucun de ces réglages expérimentaux ne reste activé.

Le tableau précède le dernier ajustement de BUP_Read. La boucle du BIOS
US à 0607d674 prend 30 cycles du modèle par octet et 78 supplémentaires
à chaque changement de bloc (31 puis 209 transitions sur les deux fichiers).
Le HLE ajoute 22 cycles aux huit du bus et avance les périphériques par
échéance. L'appel reste atomique côté CPU. Les commandes RESENAB et RESDISA
appliquent leur effet après 92 horloges SMPC. BUP_SetDate accepte le
32 décembre produit par GetDate. Sur 101 376 combinaisons (256 années,
12 mois, jours 0 à 32), R0 correspond au BIOS US. Les 19 tests Saturn
passent. Refaire le rejeu après le changement de coût de BUP_Read.

#### Reprise — ordre des deux appels et calendrier du HLE

**3810M reste désynchronisé au choix du journal.** Publication vérifiée
par `tasdb emu *.cue 69997 --id 3810M` (BizHawk 2.2.1). Sur 1 701 trames
à vitesse CD par défaut et entrées inchangées, les deux HLE (direct et
`us-1.00a`) ont la même image à 1302, différente du BIOS US. Les trois
images coïncident à 1400 et 1700, sur la saisie de nom. Le profil HLE lit
0040 à 1301 au cycle 587 589 646. Même en réactivant séparément PADLATCH,
la première lecture de `0604936c` donne 0040 avec BIOS à 1302 et en HLE
direct à 1303. Le succès indiqué en fin de journal est historique.

##### Ordre d'exécution dans la référence

Harnais `imgref12k.cpp` avec `ref.pad` (21 gaps puis les entrées),
`REF_PADWATCH=1 DP_REF_FRAMES=1306`. Dans `SH7095::Step`, relever
`PC - 4`, `PR` et `timestamp` à l'entrée. Le compteur de la référence
repart à chaque trame et les trames commencent à **1**. Le tableau
donne les horodatages locaux dans l'ordre d'exécution.

| Trame | Événements dans BizHawk |
|---|---|
| 1299 | Trois passages de 06047e5c, aux temps 299053, 334129 et 458297 |
| 1301 | SMPC 06006746 à 424516, tâches 060451c2 à 456198, décodeur 06047e5c à 457213 (0000) |
| 1302 | Tâches à 8500, décodeur à 20115 (0080), gestionnaire 0604936c à 24119, SMPC à 424688 |
| 1303 | SMPC à 424516, tâches à 456926, décodeur à 457941 (0040), confirmation 06049488 à 461904 |

Les deux passages entourent la frontière de trame de la référence.
Aucune nouvelle lecture SMPC ne les sépare. Supprimer un appel ou
retarder artificiellement le mot du pad ne reproduit pas ce mécanisme.

Pour ordonner les passages du SH-2 maître de deepeel, ajouter ces
variables à la commande de rejeu sur 1 401 trames. La trace donne le PC
avant le pas, PR et le compteur global de cycles (trames en base 0).

```sh
export DEEPEEL_SAT_PCHIT=60451c2,6047e5c,604936c,6006746
export DEEPEEL_SAT_PCHIT_FROM=1295 DEEPEEL_SAT_PCHIT_TO=1305
export DEEPEEL_SAT_PCHIT_TRACE=1
```

Avec BIOS, les deux appels du décodeur à 1300 (587106841 et 587150346)
sont bien entre les lectures SMPC de Start et de A, comme dans la
référence après conversion de base. Mais **le gestionnaire manque lors
du second appel**. Il ne passe qu'à 1302, deux fois, après la lecture
SMPC du relâchement. En HLE direct les deux appels arrivent à 1301
(587558150 et 587586079), après la lecture de A. Le gestionnaire suit
le second à 587589591. Les captures à 1400 restent identiques avec
et sans la sonde. L'écart commence avant Start. En base 1, à 1296–1299,
le nombre de passages du décodeur est 0/0/0/3 dans la référence,
2/2/0/2 avec BIOS et 2/0/2/0 en HLE. Remonter à l'activation du nœud
060d28e0 et à la préparation de la liste avant 1295.

**Essai isolé écarté.** En appliquant les longueurs de ligne du
`HTimings` de la référence (427 ou 455 points de quatre cycles selon
TVMD), avec adaptation des délais SMPC mais cadence CD inchangée,
les deux voies passent 1d8f à 745 et 0245 à 1034. La première lecture
de 0604936c n'arrive qu'à 1436 et donne zéro. Pour un nouvel essai,
convertir aussi les délais du lecteur CD selon l'horloge sélectionnée.

##### Sauvegarde HLE

L'entrée 9 de la table BUP (`BUP_GetDate`) décode les minutes depuis
1980 en six octets et renvoie l'année sur huit bits dans R0. Comparaison
locale avec la routine SH-2 de la bibliothèque du BIOS US chargée dans
la RAM haute de NiGHTS (pointeur à 06000354, entrée à +36, code à
0607de70 dans cette capture). Sur 12 000 valeurs, les six octets et R0
coïncident. Le test `saturn_hle` conserve huit cas, dont le 32 décembre
au jour 366 et le même jour de semaine aux jours 43889 et 43890.
C'est le comportement observé du BIOS US. La trace `DEEPEEL_SAT_BUPLOG=1`
du profil américain jusqu'à 1700 contient les fonctions 3, 4, 5, 7 et
10. L'entrée 9 n'intervient donc pas dans ce blocage.

#### Reprise — INTBACK, BIOS US et deux démarrages HLE

**3810M reste désynchronisé au choix du journal.** NiGHTS USA RE, 69 997
trames, BizHawk 2.2.1, publication vérifiée avec la base locale TASVideos.
Rejeu des 1 701 premières trames sans décaler le film, modifier la vitesse
du CD ni activer PADLATCH. Les numéros ci-dessous commencent à zéro.
Ce sont des observations des émulateurs.

Dans m0boy, `saturn_devices.c` mémorise la demande INTBACK, attend la
sortie de VBlank pour le balayage et publie le rapport à l'échéance de
chaque phase. CONTINUE garde le rapport d'état lisible pendant le balayage.
Les modes des ports proviennent d'IREG1. Un port désactivé ne fournit
aucun octet. D'après la séquence JR_EAT de `ref/waterbox/ss/smpc.cpp`,
une manette numérique et un port vide prennent 1 430 horloges SMPC
(9 681 cycles du modèle). Le test `saturn_pad` couvre aussi une commande
en dernière ligne de VBlank. L'échantillonnage reste groupé en fin
de balayage. Pour le pad 3D, le modèle compte les 14 lectures de
demi-octet (identifiant et six octets), puis les 16 demi-octets de
sortie. Il suppose TL prêt à chaque lecture. Avec une manette numérique
au second port, cela donne 2 466 horloges SMPC, soit 16 694 cycles.

| Démarrage | Play 4ddf | Play 1d8f | Play 0245 | Lecture de 0604936c |
|---|---|---|---|---|
| BIOS US | 702 et 706 | 747 | 1035 | A à 1302, puis zéro à 1302 |
| HLE direct | 209 | 747 | 1035 | A à 1301, puis zéro à 1303 |
| HLE us-1.00a | 209 | 747 | 1035 | A à 1301, puis zéro à 1303 |

Start reste lu par `06010bee` à 136 (f7, cycle 61 378 413). Les captures
des trois modes sont désormais identiques octet pour octet à 1300,
1400 (saisie « A ») et 1700 (« AA »). Auparavant le HLE direct affichait
NEW GAME puis « NIGHTS ». La référence affiche Dreams à 1400. Les trois
modes écrivent 1 à `0604952c` à 1301 puis l'effacent seize cycles après
la lecture de 0040 (A) au lieu de 0080 (Start). Avec BIOS, cette lecture arrive au cycle
588 013 243. Avec les deux HLE, elle arrive au cycle 587 589 646.

**Correction de vocabulaire pour tout l'historique.** À 1300, la ligne
d'entrée du film porte S (Start), puis A à 1301. Le SMPC donne f7
puis fb, respectivement les bits actifs bas 3 et 2. Le mot 0080
du jeu désigne ici Start, appelé « B » par erreur dans les anciennes
notes. Pour comparer le SMPC au décodeur, utiliser
`DEEPEEL_SAT_WATCHR=20100025:1 DEEPEEL_SAT_WATCHW=6047f1e:2`.

Pour reproduire, reprendre la commande de la section Start sur 1 701
trames avec `DEEPEEL_SAT_WATCHR=6047f1e:2 DEEPEEL_SAT_WATCHW=604952c:1`,
`DEEPEEL_SAT_SNAPSHOT=1300,1400,1700` et un `DEEPEEL_SAT_SNAPSHOT_DIR`
par essai. Retirer `--bios` et son argument pour le HLE direct ou les
remplacer par `--bios-hle us-1.00a` pour le profil américain.

À 1300, 1301 et 1302, `06006746` lit f7, fb, ff aux cycles
587 085 082, 587 536 390 et 587 987 699 avec BIOS. En HLE direct,
seule la deuxième lecture diffère d'un cycle (+1). En revanche,
`06047ece` écrit 0000 puis 0080 à 1300 et 0040 puis 0000 à 1302
avec BIOS. En HLE direct, il écrit 0080 puis 0040 à 1301, à 27 874
cycles d'intervalle. La prochaine sonde doit comparer les deux appels
du décodeur avec la mise en file des tâches de `060451c2` dans la
référence. L'écart entre les démarrages apparaît après la lecture SMPC.

**Essai écarté avant prise en compte du coût série 3D.** Le jeu écrit 08 dans IREG1 au démarrage. En réservant
la durée du dernier balayage plus 5 000 horloges SMPC avant VBlank
(approximation de JRS.OptWaitUntilTime), le BIOS ne joue 4ddf qu'à 707
puis 1d8f à 1026 et 0245 à 1350. Les deux HLE passent à 214, 746 et 1034.
Avant de réintroduire cette attente, comparer le moment de la mise à jour
des entrées par MidSync avec la limite de trame de deepeel.

#### Avant le balayage des ports — Start reconnu sans décaler le film

NiGHTS USA RE, 3810M, BizHawk 2.2.1 (TASVideos). Avec le BIOS US et
les entrées d'origine, **Start est maintenant consommé**. Aucun décalage
du film, PADLATCH, changement de vitesse CD ou traitement propre au jeu.
Les chiffres ci-dessous décrivent les émulateurs.

Le problème de Start venait de l'ordre des accès. Dans la référence,
sonder `060408e5` dans `SH7095::MemReadRT` et les écritures dans
`BusRW`. La sonde de bus seule manque les lectures en cache.
La référence écrit f7 à 136. À 137, le PC observé `06010bf2`
(instruction `06010bee`) lit l'octet **avant** le remplacement par ff.
Avec les 300 cycles initiaux de deepeel, l'interruption SMPC écrasait
cet octet 168 cycles avant la lecture.

Dans `../m0boy/targets/saturn/runtime/saturn_devices.c`, l'échéance
d'INTBACK utilise les durées de `smpc.cpp` de Saturnus à 4 MHz.
La demande d'état prend 952 horloges SMPC et le balayage des ports au
minimum 120 + 2 × 380, soit respectivement 6 445 et 5 958 cycles du
modèle courant. CONTINUE programme sa propre échéance. Le test
`saturn_pad` vérifie SF et les interruptions des deux phases.
C'est une approximation. Les registres OREG sont encore remplis dès la
commande. L'attente de fin de VBlank et les échanges série spécifiques
à chaque manette restent à modéliser.

Reprendre la commande de la section Start avec les deux sondes
`DEEPEEL_SAT_WATCHW=60408e5:1 DEEPEEL_SAT_WATCHR=60408e5:1` sur 145
trames. À 135, `0601051e` écrit f7. À 136, `06010bee` lit f7 au cycle
61 378 410 et `06010500` écrit ff au cycle 61 384 073.

| Commande | BizHawk (base 1) | BIOS US (base 0) | Écart BIOS après conversion |
|---|---:|---:|---:|
| Premier 7500 | 225 | 224 | 0 |
| Play 0096 | 231 | 234 | +4 |
| Premier Play 4ddf | 706 | 702 | −3 |
| Second Play 4ddf | 708 | 707 | 0 |
| Play 1d8f | 752 | 748 | −3 |
| Play 0245 | 1036 | 1036 | +1 |

**3810M reste désynchronisé à la sélection du journal.** Captures
`DEEPEEL_SAT_SNAPSHOT=1300,1400,1700` sur 1 701 trames avec
`DEEPEEL_SAT_SNAPSHOT_DIR` distinct pour chaque essai. Le BIOS US
affiche le fondu de Select Diary, puis la saisie « A », puis « AA ».
La référence est déjà sur Dreams à 1400. Le HLE affiche NEW GAME à
1400 et la saisie « NIGHTS » à 1700. En démarrage direct, les Play
4ddf (une fois), 1d8f et 0245 restent à 209, 747 et 1035.
Les dumps de sauvegarde à 1400 restent identiques entre BIOS et HLE.

Avec `DEEPEEL_SAT_WATCHR=6047f1e:2 DEEPEEL_SAT_WATCHW=604952c:1`
sur 1 320 trames avec BIOS US, la trame 1302 reproduit le défaut de la
liste. Au cycle 588 013 043, `06049196` écrit 1 à `0604952c`.
Au cycle 588 040 954, `0604936c` lit 0040 (A) au lieu de 0080 (B).
Seize cycles plus tard, `06049384` remet la liste à zéro. Comparer
maintenant l'ordre des deux passages du décodeur avec l'interruption
SMPC et la fin de VBlank, sans activer PADLATCH.

#### Avant correction INTBACK — phase du BIOS et coût des accès à la sauvegarde

**3810M reste désynchronisé.** NiGHTS USA RE, 69 997 trames, publication
BizHawk 2.2.1 vérifiée par `tasdb emu *.cue 69997 --id 3810M`. Essais
sur 1 401 trames sans décalage, PADLATCH ni changement de vitesse.
Ces chiffres comparent des émulateurs. Ils ne mesurent pas la console.

##### Le compteur change de phase pendant le démarrage

Dans le harnais BizHawk 2.2.1, tracer les écritures à `0604089e` dans
`BusRW` de `ss.cpp` (RAM haute, avant l'accès, `IsWrite`). Les PC de la
sonde de référence sont en avance de 4 octets sur les instructions
correspondantes. Dans deepeel, reprendre la commande de la section Start
sur 145 trames avec `DEEPEEL_SAT_WATCHW=604089e:2`.

| Écriture (PC deepeel) | Référence, base 1 | deepeel, base 0 |
|---|---|---|
| Initialisation 060107a0 | 68 | 57 |
| Premier incrément 0601032a | 68 | 58 |
| Remise à zéro 060102d2 | 78 après 10 | 66 après 8 |
| Zéros de 060109c8 | 78, 80, 105, 107 | 66, 68, 90, 92 |
| Zéros périodiques de 0601034e autour de Start | 135, 137 | 134, 136 |

Le détail décisif est le retour en `060109c8` après la boucle de calcul.
Dans la référence, à 105, le compteur vient de passer à **1**. Le retour
l'efface, ce qui décale le prochain zéro périodique de 106 à 107.
Dans deepeel, à 90, le compteur vient déjà de retomber à **0**. La phase
ne change pas. À l'instant de Start (136 du film, 135 dans deepeel),
le compteur vaut 1 dans les deux cas. Il faut donc aussi comparer le moment
où la réponse INTBACK devient visible au consommateur dans la référence.

Les sondes `DP_REF_PCSAMPLE=1` et `DEEPEEL_SAT_PCSAMPLE=1` retrouvent
la boucle autour de `060136c4..0601371e` respectivement à 82–103
(avec un passage en `060132aa` à 86) et 71–90. Avec
`DEEPEEL_SAT_WATCHPC=60136d0`, le premier MOV.B lit la ROM BIOS
(R1 = 00024036, R0 = 10) et la destination R2 vaut 06080000.
Dans la référence, entre 82 et 104, la branche BIOS de BusRW compte
entre 40 001 et 50 000 lectures de 16 bits dans [24000,40000[.
La première est à 2403e, cohérente avec le remplissage par ligne de
16 octets de SH7095. À huit cycles par transfert, ce sous-ensemble
représente moins d'une trame. Prochaine mesure, distinguer les défauts de
cache des attentes d'exécution dans cette boucle avant de changer le coût
des lectures ROM.

##### RAM de sauvegarde interne

Dans `../m0boy/targets/saturn/runtime/sh2.c`, chaque transfert de RAM
de sauvegarde coûte désormais huit cycles de bus selon Saturnus
(`ss.cpp`, BusRW, Backup RAM). Un mot de 32 bits demande deux transferts.
Le HLE débite ces cycles au retour du service BUP. Le formatage passe
de 1 à 262 145 cycles. Le service reste atomique et ne simule pas les
instructions internes du BIOS. Le test HLE vérifie aussi les accès SH-2
de 16 et 32 bits et l'absence de coût résiduel après formatage.

| Play | BIOS avant → après | HLE avant → après |
|---|---|---|
| 4ddf | 869 → 870, puis 987 → 987 | 209 → 209, une fois |
| 1d8f | 1027 → 1027 | 747 → 747 |
| 0245 | 1351 → 1351 | 1035 → 1035 |

Premier 7500 du BIOS toujours à 392. Les quatre dumps de 65 536 octets
à 1400 sont identiques avec `cmp`. Pour reproduire, utiliser la commande
de la section Start avec `DEEPEEL_SAT_RAMDUMP=180000:10000:1400:CHEMIN`,
puis sans `--bios` ni son argument avec un autre chemin. Les 19 tests
de `ctest --test-dir build-nolto -R saturn --output-on-failure` passent.

#### Reprise — consommation de Start par le BIOS US et langue BUP

**3810M reste désynchronisé.** Essais sur NiGHTS USA RE, publication
BizHawk 2.2.1 résolue par TASVideos. Les compteurs ci-dessous sont ceux
de deepeel, base zéro. Aucune mesure sur console.

Avec les entrées d'origine, le BIOS recopie bien Start depuis OREG2.
C'est la lecture suivante qui le manque. Pour reproduire, reprendre la
commande de la section Start avec 145 trames et les deux sondes
`DEEPEEL_SAT_WATCHW=60408e5:1 DEEPEEL_SAT_WATCHR=60408e5:1`. Refaire
avec `DEEPEEL_SAT_WATCHW=604089e:2` pour voir le compteur du BIOS.

| Trame | Compteur à 0604089e | Écriture à 060408e5 par 0601051e | Lecture par 06010bee |
|---|---|---|---|
| 134 | 2 puis 0 | ff | ff |
| 135 | 1 | f7 (Start) | aucune |
| 136 | 2 puis 0 | ff | ff |

La boucle en `06010d22` attend que le compteur soit nul. Le BIOS
l'incrémente en `0601032a` et le remet à zéro en `0601034e`. Avec le
témoin +1, `06010bee` lit f7 à 136 et la commande 7500 arrive à 224
au lieu de 392. Aucun décalage ajouté au moteur. Prochaine comparaison
avec la référence, relever l'initialisation du compteur en `060107a0`
(57), sa remise à zéro en `060102d2` (66) et la première lecture en
`06010bee` (66). Vérifier la phase avant de changer le timing SMPC.

**Correction HLE dans m0boy.** Le diagnostic précédent confondait le
terminateur du commentaire (+22) et la langue (+23). Avec
`DEEPEEL_SAT_WATCHR=6001fa8:20`, le BIOS lit zéro à `06001fbf` en
`0607cc84` à 829 et 832. Pour le second fichier, `0607cc86` écrit cet
octet à `2018119f`. La lecture du répertoire restitue la langue à +23
et termine le commentaire à +22. Le test HLE vérifie les deux champs
avec une langue non nulle et un tampon de sortie prérempli à +22.

Après correction, le HLE lit zéro à la même adresse à 173 et 174
(sonde `DEEPEEL_SAT_WATCHR=6001fbf:1`). Les dumps de 65 536 octets
à 1400 sont identiques avec et sans BIOS, y compris les 32 768 octets
utiles. Pour vérifier, reprendre les deux commandes ci-dessous avec
`DEEPEEL_SAT_RAMDUMP=180000:10000:1400:CHEMIN` et comparer les fichiers
avec `cmp`. Sur 1 401 trames sans décalage, le HLE relit les deux
fichiers. Les Play restent à 209 (4ddf, une seule fois), 747 (1d8f)
et 1035 (0245). La correction de sauvegarde ne résout donc pas la synchro.

#### Avant correction — sauvegardes internes de NiGHTS

**3810M reste désynchronisé.** Essais sur 1 401 trames avec les entrées
d'origine, sans décalage, PADLATCH ni modification de vitesse. Publication
résolue par TASVideos avec `tasdb emu *.cue 69997 --id 3810M` (BizHawk
2.2.1). Les valeurs suivantes décrivent les émulateurs.

- Avec BIOS US, premier 7500 à 392, Play 0096 à 402, les deux Play 4ddf
  à 869 et 987, 1d8f à 1027 et 0245 à 1351. La piste Start reste ouverte.
- Sans BIOS, l'arrêt sur `0007d708` à 173 est levé. Le HLE crée les deux
  fichiers puis les relit (deux appels BUP_Read). Play 4ddf à 209, pas de
  second Play 4ddf, 1d8f à 747 et 0245 à 1035. À 1400, **Select Diary**
  avec NEW GAME sélectionné, contre Dreams pour la référence. Le démarrage
  direct saute l'animation BIOS et change l'origine temporelle du jeu.
- Dans `../m0boy/targets/saturn/runtime/sh2.c`, les services BUP du
  périphérique interne passent par les octets impairs du bus. Le répertoire,
  l'espace libre, la lecture, la vérification, la suppression et l'écriture
  utilisent les mêmes chaînes de blocs. Les tests de `test_saturn_hle.c`
  couvrent notamment une table sur deux blocs, une chaîne cyclique,
  l'échec d'une réécriture et une allocation fragmentée.
- Comparaison de la RAM de sauvegarde après création des deux fichiers,
  HLE à 300 et BIOS US à 1400. Sur 32 768 octets utiles, seul `0018119f`
  diffère (langue de NIGHTS___02, A-life, bloc 35). HLE = 1, BIOS = 0.
  Le HLE lit bien 1 dans le descripteur à `06001fbe` à 174, après 0 à
  173 pour NIGHTS___01. Comparer la préparation du second descripteur dans
  les deux démarrages avant de modifier le codage de la langue.

Pour reproduire, reprendre la commande de la section suivante avec
`DEEPEEL_SAT_RAMDUMP=180000:10000:1400:/tmp/bios.bup`. Retirer `--bios`
et son argument pour le HLE, activer `DEEPEEL_SAT_BUPLOG=1` et employer
`DEEPEEL_SAT_RAMDUMP=180000:10000:300:/tmp/hle.bup`. La commande
`cmp -l /tmp/bios.bup /tmp/hle.bup` indique la position 4512 (base 1).

#### Reprise prioritaire — Start au démarrage et réponse du bloc CD

**3810M reste désynchronisé avec ses entrées d'origine.** Le premier
écart décisif observé précède le chargement XA. Le BIOS reçoit Start à la
trame 136 du film, mais poursuit son animation. À vitesse normale, le
second Play existe bien, à 987, après le Start de 986. À vitesse doublée,
il manque. Chercher en priorité la phase de traitement du pad par le BIOS.

Traces du BIOS US et de la publication BizHawk 2.2.1 résolue par TASVideos.
Les numéros ci-dessous sont ceux des journaux bruts. Le compteur interne
de deepeel commence à 0, celui du harnais de référence à 1. Les colonnes
+1 sont des témoins avec `DP_TAS_PAD_SHIFT=1`, sans modification du BK2.
Aucun essai n'utilise `PADLATCH`. Ce sont des observations d'émulateurs.

| Commande | Réf. | Normal | Normal +1 | Vitesse ×2 | ×2 +1 |
|---|---:|---:|---:|---:|---:|
| Premier 7500 | 225 | 392 | 224 | 392 | 224 |
| Play 0096 | 231 | 402 | 234 | 402 | 234 |
| Play 4ddf 0080 013b | 706 | 869 | 701 | 851 | 683 |
| Play 4ddf ff80 0113 | 708 | 987 | 708 | absent | 708 |
| Play 1d8f | 752 | 1027 | 749 | 1027 | 748 |
| Play 0245 | 1036 | 1351 | 1037 | 1350 | 1037 |

**Contrôle visuel du témoin +1 à vitesse normale.** Malgré le chargement
de 0245 à 1037, la capture à 1300 montre encore le fondu de Select Diary.
À 1400, la saisie du nom affiche « A » alors que la référence affiche
Dreams avec Claris. Le rapprochement des dates CD ne suffit donc pas à
valider le rejeu. Captures obtenues avec `DEEPEEL_SAT_SNAPSHOT=1300,1400`
et `DEEPEEL_SAT_SNAPSHOT_DIR` pointant sur un répertoire existant.

**Expériences de contrôle.** Dans le harnais de référence, neutraliser
uniquement Start à 136 supprime le premier 7500 jusqu'à 410 inclus.
Neutraliser uniquement Start à 706 conserve le premier Play à 706 et
supprime le second jusqu'à 770 inclus. Dans deepeel à vitesse ×2, décaler
les entrées de +146 à partir de 700 conserve le premier Play à 851 et
donne le second à 852, puis 1d8f à 893. La commande dépend donc de la
fenêtre de saisie. Aucun décalage n'a été activé par défaut.

Le BIOS lit OREG2 à `060104f4` chaque trame autour de Start. Sur le film
intact, `20100025` vaut `ff / f7 / ff` aux compteurs 134 / 135 / 136.
Dans le balayage −2, −1, 0, +1, +2, le premier 7500 tombe respectivement
à 392, 222, 392, 224, 392. Prochaine mesure utile, suivre le bit 3 actif
bas après `060104f4` jusqu'au consommateur du BIOS et comparer sa cadence
à la référence. Vérifier aussi les changements d'horloge SMPC au démarrage.

**Rectification du relevé CD ci-dessous.** Dans `cdb.cpp`, `MakeReport`
met CONTROL/ADR dans l'octet haut de CR2 et le numéro de piste dans
l'octet bas. La piste 2 est MODE2. La trace `REF_CDRR=1` prise dès
l'écriture du premier Play montre, dans l'ordre suivant, les quatre mots
que le pilote lit en `060683ba..060683c8`.

| Étape | Référence et deepeel corrigé |
|---|---|
| Réponse au Play, position précédente | `0080 4101 0100 12c7` |
| Commande 5100 suivante | `0000 0000 0000 0000` |
| Get Status, cible occupée | `0000 4102 0100 4ddf` |
| Get Status en recherche | `0400 4102 0100 4ddf` |

Le bloc CD de m0boy déduit la piste de la TOC et distingue BUSY de SEEK
dans le délai de recherche existant. Un Play avec le bit 7 du mode actif
peut changer la fin d'un flux en cours sans relancer la recherche ni
perdre la fraction de secteur écoulée. Les tests couvrent les pistes de
données et audio, ainsi que le changement de fin pendant la recherche et
pendant la lecture. Les 19 tests Saturn passent dans `build-nolto`.

Pour reproduire depuis `output/nights`, ajouter `DP_TAS_PAD_SHIFT=1`
pour le témoin, ou `DEEPEEL_SAT_CD_SPEED=2` pour la vitesse doublée.
La sonde de lecture s'active désormais seule.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
SATURN_CD_LOG=1 DEEPEEL_SAT_WATCHR=20100025:1 \
  ../../build-nolto/deepeel saturn explore *.cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-no-image --dsy-frames 1401 2>start-cd.log
grep -E '^cd#.* 1080 |^rwatch frame=13[456] ' start-cd.log
```

#### État de reprise — 14 décembre 2026 (nuit)

**Vérifié sur le cœur à jour** (`build-nolto`, m0boy `4226544`), sans
modification du noyau :

- `ctest --test-dir build-nolto -R saturn` : **19/19**.
- Balayage des résolutions : `bars` avec quatorze appuis R espacés de 65
  trames (`--series 530 1440 --step 65`), puis `saturn_240p_compare.py
  --check` : **15/15 états identiques octet pour octet** à Ymir, dimensions
  comprises (320×240, 352×240, 640×224, 704×224, 640×240, 704×240, 320×448,
  352×448, 320×480, 352×480, 640×448, 704×448, 640×480, puis deux retours L).
- Campagne des 30 parcours, `--series 540 720`, origine fixe : **4116/5430
  PPM identiques**. 28 parcours atteignent 181/181 à leur phase constante
  (`checker` à −19 modulo sa période, `lag`, `scroll`, `timing`, `vertical`
  et `credits` à +1) ; `config` et `info` diffèrent par le texte/la zone.
  `gridscroll` et `shadow` sont exacts à δ=0. Nouveau relevé : `ire` diverge
  sur **une seule trame (604)**, où Ymir montre une image transitoire alors
  que deepeel a déjà l'image stable de 605 ; l'écart disparaît ensuite.

**Fenêtre de transition de `bars` (sous-mode intensité) — corrigée.** Les
24 écarts sur 86 trames (482–493 et 527–538) se reproduisaient. En comparant
l'état complet aux trames concernées : `TVMD=8010`, `BGON=0103`,
`CHCTLA=100e`, `BMPNA=0000` et les domaines `vram`/`cram` sont **identiques**
entre deepeel et Ymir. Seules les tables de cycle `CYCA0L..CYCB1U` changent
(de `44ff/ffff…` à `eeee/ffff…` de 483 à 492, retour à 493). Ymir compose du
noir sur 483–493 ; deepeel affichait la mire.

Cause : ces tables sont les motifs d'accès VRAM (`CYC`). Un plan normal ne
lit ses données bitmap/cellules que si le motif lui réserve assez de créneaux
« Character Pattern » ; sinon les lectures rendent zéro. Avec
`BGON=0103`, le stylo transparent de NBG0 est désactivé (bit 8), donc
l'indice 0 donne `CRAM[512]=0000`, soit du noir. Ymir applique
`bgParams.charPatAccess` (`vdp_state.hpp`, `CalcAccessPatterns`) ; deepeel
ignorait `CYC` hors mode caractère.

Le moteur compte maintenant les créneaux CP par banque (nombre requis selon
le format couleur : 1 pour 16c, 2 pour 256c, 4 pour 2048c/RGB555, 8 pour
RGB888 ; tables absentes = mode historique). Sans assez de créneaux, la
lecture de données vaut zéro au lieu d'être sautée. Côté Vulkan, le shader
`vdp2.comp` applique la même règle (`characterPatternAccessible`) et les
tests `saturn_vdp`/`saturn_vulkan` fixent le cas : aucune créneau → noir
opaque, deux créneaux → mire restaurée, tables à zéro → chemin historique.

Résultat mesuré : **4 écarts sur 86 trames** au lieu de 24, uniquement aux
bords de fenêtre (482, 493, 527, 538), décalage d'une trame entre l'écriture
`CYC` de la suite et la composition. Les 483–492 et 528–537 sont identiques
octet pour octet à Ymir. La campagne des 30 parcours est inchangée (0 PPM
modifié sur 5430) et le balayage des résolutions reste 15/15 exact.

Même contrôle sur les autres sous-modes d'intensité avec les deux appuis A :
`white` 2 écarts, `ire` 3 (bords), `gray` **5** (bords), et `sprite` reste
0/181. Pour `gray`, la mire est un plan caractère : sans créneau CP, Ymir
ignore toutes les permissions du plan, donc le nom **et** les données se
lisent à zéro (et `BGON` bit 8 rend l'indice 0 opaque). Deepeel ne lisait à
zéro que les données. La règle est désormais : si le plan n'a pas assez de
créneaux CP, le nom aussi vaut zéro ; s'il en a assez, le filtre par banque
d'adresse garde le comportement historique (un nom inaccessible masque la
cellule). Une permission PN appliquée *par adresse* avait été essayée avant
et noircissait trois quadrants de `sprite` : l'adressage des plans A–D
(`MPABN`/`MPCDN`, masque `0x7f/0x3f`, pages de 8/16 Kio) reste plus grossier
que `CalcPageBaseAddress` de Ymir et devra être repris pour aller plus loin,
mais il n'est plus nécessaire pour `gray`. Les écarts restants des
sous-modes sont tous des bords de fenêtre d'une trame.

**NiGHTS : la synchronisation documentée n'est plus reproduite par le cœur
actuel.** Avec la commande historique (`CD_SPEED=2`, `PADLATCH=1`,
`PADLATCH_FROM=1300`, BIOS US, TAS 3810M intact) :

| Événement | Documenté (13 déc.) | Mesuré (14 déc.) |
|---|---:|---:|
| Écran titre | ~1000 | encore affiché à 1250 |
| Select Diary | ~1300 | 1300, puis 1700–2100 |
| Fondu vers Dreams | — | 2196–2226 (noir), 2260–2292 (retour) |
| Dreams (Claris) | 1400 | 2300–2400 |
| Intro en vol | 1700 | 2500–2700 |

Le nom du journal n'est plus « NIGHTS » : `06049530` contient `AAAABBBB` et
le drapeau `0604952c` vaut 0 aux trames 1302, 1400 et 1700. Le menu part donc
en saisie de nom, d'où le détour d'environ 900 trames avant Dreams. Sans
`PADLATCH_FROM`, même résultat (`AAAAAAAA`). La correction d'ordre du pad
SMPC (`4226544`) **n'est pas la cause** : reconstruire avec l'ancien ordre
`X Y Z R L` donne exactement les mêmes captures (titre 1250, Dreams 2300,
Select Diary 1700). L'écart vient donc du décalage de la chaîne
prepare → builder → gestionnaire sous le cœur plus fidèle (interlocks SH-2
`d68fac5`, statut VDP2 `f86b061`), déjà décrit comme parité du tick de
tâches. `PADLATCH` reste un contournement calé sur l'ancienne chronologie,
pas une solution.

**Mesures de la chaîne de tâches (14 déc., cœur actuel).** Nouveau
diagnostic `DEEPEEL_SAT_PCHIT_FETCH=PC[,…]` : il compte les exécutions depuis
les *fetches* d'instruction (`observed(SATURN_FETCH)`), donc il voit les deux
SH-2, contrairement à `DEEPEEL_SAT_PCHIT` qui ne voit que le maître. Fenêtre
réglable par `DEEPEEL_SAT_PCHIT_FROM`/`_TO` (idem pour `PCHIT`).

- Avec `CD_SPEED=2` et `PADLATCH_FROM=1300`, sur 1300..1800 :
  `0604a4b8` (prepare), `06049190` (builder), `0604936c` (gestionnaire) et
  `06049488` (confirmateur) ont **zéro exécution**, sur les deux CPU. Le
  journal n'est donc pas seulement « vidé » : toute la chaîne de la liste
  n'est jamais entrée.
- Le drapeau de liste `0604952c` n'est écrit qu'aux trames 3, 64, 523 et 540
  (toujours 0). Le mot pad décodé `06047f1e` n'est écrit qu'aux trames
  276–310 puis 523 et 540 : `PADLATCH` agit sur une variable que le menu
  courant n'écrit plus après 1300, d'où son inefficacité.
- `060451c2` (processeur de tâches) s'exécute **2 fois par trame paire et 0
  fois par trame impaire** (comptage fetch, les deux CPU) : la parité du tick
  de tâches est toujours celle décrite plus bas.
- Le journal finit par exister (`06049530 = « AAAABBBB »`) parce que le jeu
  passe par NEW GAME et la saisie de nom, puis Dreams vers 2300 ; ce n'est
  pas la liste NIGHTS de la référence.
- **Rien ne pointe vers `0604a4b8`** dans les 2 Mio de WRAM à la trame 1300
  (recherche du mot big-endian dans LWRAM et HWRAM : seul `0604a4b4` le
  contient, et ce sont deux instructions `0604 a4b8`, pas une donnée). Aucun
  `bsr` du code chargé ne vise non plus `0604a4b8`, `06049190`, `0604936c`
  ni `06049488`. Le callback de préparation n'est donc pas seulement « mal
  appelé » : il n'est pas enregistré dans l'état courant.
- `0604a4a8..0604a4b8` est lu par le code `06039xxx` aux trames 66–310
  (valeurs encore nulles), plus jamais après : la table du menu d'avant
  l'écran n'est pas réutilisée par l'écran journal.
- **Ce n'est pas une régression des commits de timing récents** : avec m0boy
  reconstruit à `ec8d30b` (avant les interlocks SH-2 `d68fac5`), la chaîne
  prepare/builder/gestionnaire/confirmateur reste à zéro exécution entre 1290
  et 1340, avec `PADLATCH` dès 0 comme depuis 1300, et `INPUTONCE=1` ne la
  déclenche pas davantage. Les deux SH-2 sont couverts par le compteur fetch.
- Le déclencheur manquant est donc en amont, dans l'ouverture de l'écran
  journal (chargement/registration de son script), pas dans la file de tâches
  ni dans un commit récent.

**Harnais de référence — invocation retrouvée.** `imgref12k` lit d'abord un
entier de « gap » par piste (21 pour ce disque), puis cinq entiers par trame.
Un pad sans ces 21 valeurs fait démarrer le BIOS sur le lecteur CD (image
330×240 « TRACKS 21 »). Le fichier correct est **`output/nights/ref.pad`**
(21 gaps + 1700 trames = 8521 valeurs) :

```sh
cd output/nights
g++ -pie -Wl,-Ttext-segment=0x36d00000000 -std=gnu++11 -O2 \
  -iquote ref/waterbox/ss -Iref/waterbox/emulibc -DLSB_FIRST \
  -include cstdio -include cstdarg -include cmath -include cstdint -include cstring \
  imgref12k.cpp $(find ref/waterbox/ss/obj -name '*.o' ! -name bizhawk.o) -o imgref12k_new
DP_REF_FRAMES=1700 DP_REF_WRAMDUMP=1270,1300,1310 DP_REF_WRAMDUMP_PATH=/tmp/rd/r \
  ./imgref12k_new ../../../m0boy/roms/saturn/*BIOS*US*bin *.cue *Track*.bin \
  < ref.pad >/dev/null 2>ref.log
```

Avec `ref.pad`, la trame 1400 est **identique octet pour octet** à
`refk/ref01400.ppm` (RMSE 0), et la reconstruction de `imgref12k.cpp` ajoute
`DP_REF_WRAMDUMP` (absente de l'ancien binaire). Les pads `refpad13k.pad` et
`runpad13k.pad` sont, eux, mal alignés (écran titre à 1400). `ref01400.ppm`
avait été écrasé par un essai et a été restauré depuis `ref01400.png` ;
il est vérifié par l'invocation ci-dessus.

**Chronologie de la référence autour de 1300** (dumps `ref.pad`) : images
noires jusqu'à 1300, nuages du rêve à 1310, Dreams complet à 1400. La RAM
basse contient au même moment `002ff636 = ff` et `06049530 = « AAAABBBB »`
puis `« INHGST  »` à 1305 (tampon de saisie), donc le harnais traverse aussi
une phase de nom ; la différence avec deepeel reste l'écran visible à 1300
(noir chez la référence, « Select Diary » chez deepeel) et le moment du
fondu, pas seulement la valeur du pad.

**Reproduire** (depuis `output/nights`, base TASVideos locale) :

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
DEEPEEL_SAT_CD_SPEED=2 DEEPEEL_SAT_PADLATCH=1 DEEPEEL_SAT_PADLATCH_FROM=1300 \
DEEPEEL_SAT_SNAPSHOT=1250,1300,1700,2300,2400,2700 \
DEEPEEL_SAT_SNAPSHOT_DIR=/tmp/ng "$dp" saturn explore *.cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-no-image --dsy-frames 2701
```

Le pilote Ymir `tools/ymir_hwtrace` accepte désormais `YMIR_VDP2LOG=1`
(`tvmd/bgon/chctla/bmpna` par trame) et `YMIR_CRAM_DUMP`/`YMIR_VRAM_DUMP`
avec `YMIR_CRAM_FROM`/`YMIR_CRAM_TO`, pour comparer les contenus pendant une
transition. Voir [MATERIEL.fr.md](MATERIEL.fr.md).

#### Chaîne de la référence et surcharge 060C0000 (14 déc., soir)

Sonde ajoutée au harnais local (`output/nights/ref/waterbox/ss/ss.cpp` et
`imgref12k.cpp`, non versionnés ; `ss.o` recompilé avec
`-iquote . -I../emulibc -include defs.h`, sinon `<endian.h>` système est
masqué) : `REF_WATCHVAL=valeur`, `REF_WATCHW=ADRESSE:LONGUEUR`, en plus de
`REF_CTXW`/`REF_BRK`. `REF_CTXW`, `REF_BRK`, `REF_LISTPC` et `REF_TICKW`
manquaient dans l'ancien `ss.o`.

Mesures avec `ref.pad` (l'invocation correcte) :

| Trame | Événement |
|---:|---|
| 1041 | dernière écriture du module en `060C0000` (copie du CD) |
| 1192 | `060C01D2` enqueue la tâche d'entrée `06047F68` (`060D192C`) |
| 1294 | la tâche d'entrée écrit `ctx` : `06047F72` → `060CB00F=1`, `060CB003=0` ; `0604AA3E` → `060CB006/4/7=0` |
| 1297/1299 | `ctx+2=ff`, puis nœud `0604A4B8` à `060D180C` (tête `060FFFB4`) |
| 1300 | le runner de liste `0600D20A` appelle prepare `0604A4B8` (PR `0600D20A`), efface le drapeau du slot |

Côté deepeel (même pad, `CD_SPEED=2`, `PADLATCH_FROM=1300`) :

- `0600D20A` tourne, mais uniquement sur les trames paires (0 sur les
  impaires) ; `06047F68`/`06047F72` n'exécutent **jamais**, `060C01C8`/
  `060C01D2` non plus.
- Le module en `060C0000` est **écrit pour la dernière fois à la trame 1358**
  (PC `06006F66`) contre **1041** chez la référence, soit ~317 trames de
  retard. Le contenu écrit est identique (`060C0000` en `dep1360` ==
  `ref1192` sur les premiers octets), donc c'est le même module, chargé trop
  tard.
- La lecture CD qui l'alimente commence à la trame 1350 (FAD `0x245`,
  6 secteurs) ; la séquence des lectures est la même, décalée. Le flux du jeu
  demande ce module ~300 trames après la référence.

**Comparaison des commandes CD.** Les deux logs (`DP_REF_CDLOG` côté
référence, `SATURN_CD_LOG` côté deepeel) donnent la séquence des `1080`
(Play, CR2 = FAD, CR4 = secteurs) :

| Référence | FAD | Deepeel | Retard |
|---:|---:|---:|---:|
| 231 | `150` | 402 | +171 |
| 494 | `166` | 660 | +166 |
| 498 | `170` | 669 | +171 |
| 504 | `4795` | 680 | +176 |
| 524 | `4807` | 704 | +180 |
| 619 | `4978` | 770 | +151 |
| 644 | `2838` | 791 | +147 |
| 679 | `595` | 820 | +141 |
| 693 | `4795` | 836 | +143 |
| 706 | `19935` | 851 | +145 |
| 708 | `4ddf` (CR3 `ff80`, 275 s.) | **absent** | — |
| 752 | `7567` | 1027 | +275 |
| 801 | `746` | 1065 | +264 |
| 818 | `611` | 1086 | +268 |
| 875 | `2862` | 1138 | +263 |
| 1036 | `581` (`0x245`) | 1350 | +314 |

La séquence des fichiers est la même, décalée, et le retard fait un saut de
~130 trames juste après la trame 708 : la référence émet **deux** Play sur
`0x4ddf` (315 secteurs avec CR3 `0080`, puis 275 avec CR3 `ff80`), deepeel
n'émet que le premier (trame 851). La lecture `0x51` renvoie `0000` des
deux côtés à ce moment ; le second Play est donc une commande distincte
(CR3 `ff80`, partie `ff`) que le jeu n'émet pas dans deepeel.

**Réponses CD comparées** (`REF_CDRR` côté référence, journal des lectures
de `CDB_Read` ; côté deepeel `rwatch` sur `25890008:20` et `SATURN_CD_LOG`) :

| Commande | Référence (CR1..CR4) | Deepeel avant | Deepeel après |
|---|---|---|---|
| `3000` (Get Status) | `0180 4101 0100 12c7` | `0180 4101 0100 12c7` | identique |
| `1080 4ddf 0080 013b` (Play) | `0400 4102 0100 4ddf` | `0480 4101 0100 4ddf` | `0400 4102 0100 4ddf` |

Le bit 7 de CR1 (drapeau piste de données) et CR2 (ADR 2 pour un Play
audio) différaient ; m0boy `b20c7cd` aligne la réponse de Play sur la
référence. HIRQ et les réponses `3000` étaient déjà identiques.

Le second Play n'est toutefois toujours pas émis : la surveillance des
écritures `05890020:8` pendant 848–862 montre que le jeu n'écrit jamais
CR3 `ff80` ni CR4 `0113` (il enchaîne sur `6100`/`6200`). Ce n'est donc pas
la réponse de statut du Play qui le déclenche.

Côté référence, le `ff80` est écrit par le pilote CD en `060683AE` ; les
écritures de masque HIRQ qui précèdent immédiatement viennent de `0606EB9C`,
`0606E586` et `0606DF88` (module XA/filtre). En deepeel ces trois PC
s'exécutent bien aux trames 851–865 (`DEEPEEL_SAT_PCHIT_FETCH` :
`0606EB9C` 2, `0606E586` 1, `0606DF88` 1 à la trame 851), donc le module
tourne : le verrou est l'état interne qui décide la commande, pas l'absence
du module. Piste suivante : comparer l'état du filtre/transfert
(`4603`, `0x61/0x62`, tampon) à l'entrée de `0606E586` entre les deux
moteurs.

Le verrou est donc la **date de chargement de la surcharge `060C0000`**
(lecture FAD `0x245`), décomposée en ~170 trames de décalage initial
(démarrage/menus) **plus** ~130 trames dues au second Play `0x4ddf ff80`
manquant, puis un écart qui se stabilise vers +265 avant `0x245`.

**Suite.** Aligner le chargement de `060C0000` (rythme du tampon CD vs
émission de la lecture par l'écran), puis rejouer sans `PADLATCH`. Le
décalage d'une trame aux bords de la fenêtre CYC (482/493, 527/538) reste à
dater : écrire `CYC` puis composer.

#### État de reprise — 13 décembre 2026 (soir)

**Vérifié.** Les 14 mires (`pluge color ebu smpte bars bleed gray white ire
sharp conv mono grid over`) sont identiques octet pour octet à Ymir aux 15
états du balayage R/L (320×240 initial, douze appuis R, deux L). Contrôle
stable : `bars` en 320×480 (huit appuis) et 640×448 (dix appuis) identique aux
trames 1499 et 1500. Sur les 30 parcours à 320×240, 23 sont identiques
181/181 ; `credits`, `lag`, `scroll`, `timing`, `vertical` le sont après un
décalage constant de +1, `checker` après phase, `config` et `info` diffèrent
par la région/le texte. Yabause Qt rend correctement les mires statiques (top
5 bits) et se trompe sur le drop shadow (`shadow`).

**Divergence retenue.** Des appuis R espacés de 30 trames font perdre un appui
à la suite dans deepeel (relevé : 6e appui non pris, 704×240 conservé à la
trame 745 contre 320×448 chez Ymir depuis 692). Le rendu du mode atteint reste
exact. Espacer les appuis de 65 trames pour reproduire un balayage. Voir la
section « Contrôle en fenêtres » plus bas.

**Artefacts locaux (hors dépôt).**

- `/home/m/refall` : 30 parcours, `snap*` deepeel et `ym*` Ymir, 540..720.
- `/home/m/refmodes` : 14 mires × 15 états, deepeel et Ymir.
- `/home/m/yaall` : 30 parcours Yabause (images 320×224, 540..720).
- `/home/m/refstable65_8`, `refstable65_10` : modes stables 320×480 et 640×448.
- `/home/m/live3.pad`, `/home/m/live4.pad` : sessions manette enregistrées
  (`DEEPEEL_SAT_RECORD`), non rejouées intégralement.
- Yabause Qt construit : `/home/m/yabause-qt-build/src/qt/yabause` ;
  mapping port 1 dans `~/.config/yabause/qt/yabause.ini`.
- Ymir GUI construit : `/home/m/ymir-build/apps/ymir-sdl3/ymir-sdl3`
  (0.4.2, SDL3, Vulkan désactivé). Dépendances locales utilisées pour la
  construction : `miniz`, `cereal`, `cxxopts`, `date`, `tomlplusplus`,
  `rtmidi`, `semver` sous `/home/m`, configs dans `/home/m/*-cmake` et
  `-DCMAKE_CXX_FLAGS=-I/home/m/semver/include -I/home/m/miniz-inc`.
  Lancer `ymir-sdl3 <cue>` puis choisir le BIOS US et la région dans
  l'interface ; le noyau headless de comparaison reste `build/ymir_hwtrace`.
- PDF officiels Sega : `/run/media/m/Windows/deepeel-data/sega-docs/files/`
  (118 fichiers téléchargés depuis `https://antime.kapsi.fi/sega/`).

**Modification locale non commitée.** `src/mach/saturn_machine.c` ajoute
`DEEPEEL_SAT_RECORD=fichier` au mode jeu : un masque natif de deux octets par
trame, rejouable avec `saturn explore --dsy-pad`. Documenté dans
`docs/platform/saturn/MATERIEL.fr.md`. Les 19 tests Saturn passent avec cette modification
(elle ne touche que l'écriture du pad en mode fenêtre).

**Suite.** Lancer Ymir GUI et refaire le tour ; comparer `shadow` (Yabause est
fautif) et les résolutions avec des appuis espacés. Si un écart de rendu
subsiste sur un mode stable, capturer les deux côtés et corriger dans
`../m0boy/targets/saturn/runtime`.

### 240p — commandes du pad et résolutions, 13 décembre 2026

**Correction générique dans m0boy `4226544`.** Le second octet de données
INTBACK du SMPC présentait les boutons dans l’ordre X Y Z R L au lieu de
R X Y Z L (bits 7 à 3, actifs à zéro). La suite recevait donc Z lors
d’un appui sur R et changeait de résolution avec X. Les masques de rejeu
restent identiques. Le test `saturn_pad` vérifie chaque bouton isolément
et le cas combiné X + R.

#### Reproduire le balayage

Recompiler deepeel et le pilote Ymir (`tools/ymir_hwtrace/build.sh`, en
adaptant les chemins locaux). Les deux pilotes acceptent `--step` pour
échantillonner une série. Avec `--check`, le comparateur échoue si un
PPM diffère à l’origine historique fixe 1050, dimensions comprises.
Sans `--step`, la capture continue garde ses marges de 20 trames.

```bash
R=$(realpath ../m0boy/roms/saturn)
D=$(mktemp -d "$HOME/240p-modes.XXXXXX")
options=(--series 530 1440 --step 65 --case bars)
press=()
for ((i=0; i<14; ++i)); do
  press+=(--press "$((540+65*i))" 5 "$((i<12 ? 4096 : 2048))")
done
python3 -B tools/saturn_240p.py "$R/240p/240pSuite.iso" "$D" \
  --deepeel build/deepeel "${options[@]}" "${press[@]}"
python3 -B tools/saturn_240p_compare.py "$D" "$R"/*BIOS*US*bin \
  "$R/240p/240pSuite.cue" "${options[@]}" --check
```

Sur `bars`, les 15 PPM sont identiques à Ymir. La capture initiale
est en 320×240. Les douze appuis sur R donnent successivement 352×240,
640×224, 704×224, 640×240, 704×240, 320×448, 352×448, 320×480, 352×480,
640×448, 704×448 et 640×480. Les deux appuis sur L ramènent la mire
en 704×448 puis 640×448. Les captures ont lieu 55 trames après chaque
appui. Elles contrôlent les paliers, sans couvrir les transitions.

#### Bilan des 30 parcours

Retirer `--case bars` pour tout rejouer. Sur les 450 captures HLE,
**450 dimensions conformes et 323 PPM identiques** à Ymir sans recalage.
Les 21 parcours qui changent de résolution suivent la séquence de
`bars`. Les neuf autres restent en 320×240, sauf `help` en 352×240.

| Parcours | PPM identiques par parcours |
|---|---:|
| 20 parcours sans écart | 15/15 |
| credits | 11/15 |
| shadow, gridscroll | 6/15 |
| checker, config, info, lag, scroll, timing, vertical | 0/15 |

Pour `shadow` et `gridscroll`, les écarts commencent à 920, au passage
en 320×448. À cette trame, en numérotant depuis zéro, 16 lignes paires
diffèrent sur `shadow` et 168 lignes impaires sur `gridscroll`. Examiner
la composition des champs entrelacés. Le contrôle séparé de `info` à
BIOS US et zone identiques passe à 1649 et 1650. Les 19 tests Saturn
et les trois tests de séries passent. La phase des animations, le
compteur de `config` et les interactions autres que ce balayage restent
à vérifier séparément.

#### Contrôle en fenêtres du 13 décembre 2026 — ombres et résolutions

Comparaison des mêmes entrées dans les fenêtres deepeel, Ymir et Yabause Qt
(`yabause` construit depuis le dépôt local, BIOS US, port 1 mappé sur la
8BitDo). Toutes les images citées sont des captures, pas des mesures matérielles.

- **Drop shadow** : les 181 images de `shadow` restent identiques octet pour
  octet à Ymir. Yabause Qt ne rend pas correctement cette mire ; l'écart
  observé vient de Yabause, pas du noyau.
- **Résolutions** : avec des appuis R espacés de 65 trames, les 14 mires
  restent exactes à Ymir dans les 15 états (320×240 initial, douze appuis R,
  deux L). Contrôle stable supplémentaire : `bars` à 320×480 (huit appuis) et
  640×448 (dix appuis) est identique à Ymir aux trames 1499 et 1500.
- **Appuis rapprochés** : avec 30 trames entre deux R, la suite ignore parfois
  le sixième appui dans deepeel. Au relevé, deepeel reste en 704×240 à la
  trame 745 alors que Ymir est en 320×448 depuis 692 ; le mode suivant arrive
  avec l'appui d'après. L'image du mode atteint reste exacte. C'est une
  sensibilité de l'entrée ou du debounce de la suite, pas un écart de rendu :
  espacer les appuis d'au moins 65 trames pour reproduire un balayage.
- **480i same fields** : TVMD vaut 8090 (LSMD=10, single-density interlace).
  ST-058-R2, §TVMD : ce mode montre les mêmes images dans les deux champs et
  la résolution verticale de l'image est celle du non-entrelacé. Deepeel rend
  donc 240 lignes ; Ymir en capture 480 en dupliquant les champs. Les deux
  images coïncident après moyenne des paires de lignes (MAE 0,06).

Les PDF officiels Sega sont maintenant dans
`/run/media/m/Windows/deepeel-data/sega-docs/files/` (118 fichiers).

### Reprise 240p — DMA VDP2 et trois références, 13 décembre 2026

**Grille corrigée dans m0boy `f86b061`.** Sur les neuf écarts initiaux,
`gridscroll` rejoint Ymir et `info` passe avec le BIOS et la zone identiques.
Restent le compteur de `config`, la phase de six animations et le contrôle
des sous-modes. NiGHTS reste suspendu.

#### Pourquoi la grille avançait à demi-vitesse

Sur les trames 406 à 409, le maître programme le canal 2 de la SCU
(source 26080940, destination 25F80000, longueur 120 en hexadécimal)
à 406 et 408 dans deepeel, à chaque trame dans Ymir après le préambule.
La copie de la table effaçait le bit 3 de TVSTAT. La boucle en 060125D0
lisait alors 0 pendant tout le reste du VBlank et attendait le suivant.
Le bus ignore maintenant les écritures sur TVSTAT, HCNT et VCNT. Le VDP2
met à jour ces registres en interne. Le test `saturn_scu_dma` vérifie
qu'un transfert en plein VBlank préserve les trois mots et écrit bien
VRSIZE et RAMCTL de part et d'autre des compteurs.

Sur 540..720, **181/181 PPM identiques** à Ymir pour `gridscroll`,
60 changements de chaque côté, sans décalage. Pour `lag` et `timing`,
δ passe de +2 à +1. Les six animations hors grille coïncident toutes
sur 181 images à δ +1, avec plusieurs solutions pour `checker`.
Seuls ces trois parcours ont changé sur les 5 430 images par rapport à
`$HOME/dep240new`. Les 19 tests Saturn, les trois tests de séries et
le contrôle BIOS US de `info` passent.

**Convention historique** : δ compare snap(f) à ym(1050 + f + δ).
Le pilote deepeel numérote les captures après avance à partir de 1,
Ymir nomme le rappel vidéo à partir de 0. À nombre égal d'appels
après préambule, l'indice Ymir vaut 1050 + f − 1. Les points de capture
dans le champ diffèrent aussi. Aucun recalage appliqué aux entrées ni au
moteur. Dater séparément l'écriture et la présentation avant de conclure.

#### Yabause et Saturnus

Même CUE MODE1/2048, même fichier BIOS US, même chronologie du pad.
Les valeurs suivantes caractérisent ces émulateurs et leurs réglages.

| Moteur | Tours 060052DA | Tours 060052E2 | Compteur affiché |
|---|---:|---:|---:|
| Yabause libretro 8926b0c | 3 080 | 37 076 | 40 156 |
| Saturnus BizHawk | — | — | 8 394 |
| Ymir | 1 045 | 12 856 | 13 901 |
| deepeel HLE | 1 117 | 12 863 | 13 980 |

Dans Yabause, compter les lectures de 25F80004 à chaque PC dans
`YB_HWTRACE` et retirer la lecture de sortie de chaque boucle (trames
1148 et 1149). Le résultat concorde avec l'image. Pour Saturnus,
lecture du bloc `image` DSY 1650 uniquement. Les hooks `irqlog` et
`vdp2reg` sont présents mais ne comptent pas chaque lecture de TVSTAT.
Le compteur ne donne donc pas de cible matérielle commune.

Sur la grille, les blocs `image` Yabause et Saturnus montrent le premier
déplacement à 1454, puis un tous les trois enregistrements jusqu'à 1649.
Chez Saturnus, SCXIN0 (+70 hex) passe de 8 à 7 à 1453, puis à 6 à 1456.
L'image suit un enregistrement plus tard. Le bloc `vdp2reg` de Yabause
reste à zéro à cet offset malgré le mouvement.

Contrôle complémentaire Saturnus sur les enregistrements DSY 1615..1651.
Comparaison des cinq bits hauts de chaque composante, lignes 0..223,
x=5..314 de Saturnus contre x=0..309 de deepeel (bord gauche noir).
Pour DSY(f), les images concordent avec snap(f − 1050 + k) aux k suivants
dans la recherche ±25 : grille −1 modulo 24, damier tout k pair,
lag et timing −2, scroll −19, vertical −16, crédits −11. Ce contrôle
partiel ne valide ni les bords ni la phase absolue.

Reproduction depuis memscan, avec le cœur libretro compilé après
application de `tools/yabause_dsy.patch` et le pilote Saturnus instrumenté
décrit dans [MATERIEL.fr.md](MATERIEL.fr.md). Choisir un dossier de travail
neuf hors dépôt et un chemin absolu pour la bibliothèque Yabause.

```sh
R=$(realpath ../m0boy/roms/saturn)
D=$(mktemp -d "$HOME/refs240.XXXXXX")
B=$PWD/tools/bizhawk_dsy/bin/Release/net48
BIOS=$(echo "$R"/*BIOS*US*bin)
EXE=$PWD/build/lr_dsy
ln -s "$BIOS" "$D/saturn_bios.bin"
python3 -B tools/saturn_240p.py "$R/240p/240pSuite.iso" "$D" --deepeel build/deepeel \
  --case config --case gridscroll --reference-pad --size 320 240
for n in config gridscroll; do
  p=$D/$n/pad.lr16
  (cd "$D" && DP_LR_PAD_DEVICE=1 LR_SATURN=1 LR_MASK16=1 YB_HWTRACE="$n.hw" \
    "$EXE" "$YABAUSE_SO" "$R/240p/240pSuite.cue" "$p" "$n.yb" 1651)
  MONO_PATH="$B/dll" LD_LIBRARY_PATH="$B/dll" BIZHAWK_SAT_BIOS="$BIOS" \
    BIZHAWK_SAT_MASK16=1 build/deepeel desync ingest "$D/$n.pipe" "$D/$n.out" -- \
    mono "$B/bizhawk_dsy.exe" sat "$R/240p/240pSuite.cue" "$p" "$D/$n.dsy" 1651
done
```

Sans `DP_LR_PAD_DEVICE=1`, Yabause reste au menu. Le fichier `pad.lr16`
contient le préambule de 1 050 trames et les bits libretro. Le fichier
`pad` natif reste inchangé.

#### Sous-mode bars

Avec `--case bars --series 470 555 --press 480 5 16 --press 525 5 16`,
les paliers 191 → 255 → 191 correspondent à Ymir à 470, 510 et 555.
Les transitions divergent sur 482..493 et 527..538 (24 images sur 86).
Ymir affiche du noir sur 483..493 et 528..538. Contrôler TVMD.DISP et
le moment de composition pendant la réinitialisation de la mire.

### Historique avant la protection des registres VDP2

#### État avant la correction VDP2

- **m0boy** `9f99ab3` (base `fcdbd85`) modifie
  `targets/saturn/runtime/sh2.c`. **memscan** `8e2db7c8`, `010aa170`,
  `848391ab` ajoutent les séries, le test SH-2 et le contrôle de région
  Ymir. **desync** `e5adb63` puis `e75b300` ajoutent
  `tools/frame_series.py` et corrigent sa fixture périodique.
- 30 parcours rejoués, 19/19 tests Saturn, 3/3 tests de séries et test
  local `tests/saturn_240p_info.py` verts. Les références Ymir des séries
  utilisent la région par défaut, sauf le contrôle séparé de `info`.
- Les fichiers de mesure sont locaux et régénérables. `/tmp/new240`
  contient les 30 parcours après correction, `$HOME/newseries240`
  les sept animations après modification du moteur (390..720) et
  `$HOME/measure240` les neuf séries initiales avec leurs références
  Ymir (trames absolues 1320..1790). Les commandes des sections
  suivantes permettent de repartir sans ces fichiers. Ne pas écraser
  les références initiales en réutilisant le même dossier de sortie.

| Ordre | État actuel | Travail à reprendre |
|---|---|---|
| 1. config | 13 980 contre 13 901 | Dater l’entrée dans la première boucle et détailler les IRQ |
| 2. info | 0 pixel différent à BIOS et zone égaux | Rejouer le test dédié après chaque évolution du démarrage |
| 3. checker | δ −1, 180 inversions sur 180 | Dater le premier front VBlank et la première inversion, phase ambiguë |
| 4. gridscroll | 30 changements contre 60 | Distinguer mise à jour des registres de défilement et présentation VDP2 |
| 5. lag | δ +2 | Dater le premier incrément du compteur |
| 6. timing | δ +2 | Dater le début du mouvement |
| 7. scroll | δ +1 | Tracer chargement et premier déplacement horizontal |
| 8. vertical | δ +1 | Même contrôle pour l’axe vertical |
| 9. credits | δ +1 | Dater la fin de la pause et le premier déplacement |

Les δ portent sur 540..720 inclus, après le préambule BIOS de 1 050
trames. Pour les six animations avec δ, les 181 PPM correspondent à ce
δ constant. La grille ne correspond à aucune phase sur la durée.

#### Première action technique

Dater le début du VBlank qui précède la première lecture de TVSTAT
dans chaque moteur, puis remonter au dernier point commun avant 060052DA.
Comparer les cycles d’entrée, de corps et de retour des trois IRQ.
Contrôler la cadence de trame avant d’attribuer les sept tours résiduels
de la seconde boucle.
Après chaque correction générique, reconstruire deepeel, vérifier
les tests Saturn, les 30 parcours et les séries continues. Aucun poke,
réglage propre au disque ou compensation de phase.

Après les neuf écarts, inventorier et vérifier les commandes de chaque
mire, résolutions, intensités, interactions et animations prolongées.
Le pilote accepte des remplacements de masque `--press TRAME DURÉE MASQUE`
répétables. Le contrôle par série doit également vérifier le mode atteint
et les dimensions attendues pour chaque sous-mode. Cette campagne reste
à faire. Continuer les commits signés dans chaque dépôt concerné.

#### Dépendances SH-2 — m0boy `d68fac5`

Chaque SH-2 conserve le registre général chargé jusqu’à l’instruction
suivante. La lecture immédiate coûte un cycle supplémentaire. Le test
`saturn_native` vérifie les deux chemins, le chargement dans le créneau
de branchement et l’écrasement sans lecture. `saturn_slave` intercale
un NOP de l’esclave entre le chargement et l’addition du maître.

Mesure sur `config` après correction, avec les mêmes entrées et le HLE.

| PC | Tours | Première lecture | Lecture de sortie | Écart en tours avec Ymir |
|---|---:|---:|---:|---:|
| 060052DA | 1 117 | 60 890 859 | 60 926 724 | +72 |
| 060052E2 | 12 863 | 60 926 748 | 61 338 563 | +7 |

Sur 13 980 intervalles, 13 975 durent **32 cycles** comme dans Ymir.
Le premier tour de chaque boucle dure 33 cycles contre 34. Les trois
autres intervalles contiennent les IRQ 1 à 060052DC (152 cycles), 7 à
060052E4 (99) et 0 à 060052E4 (163), contre 172, 112 et 174 dans Ymir.
Les PC d’interruption diffèrent pour les deux premières. L’intervalle
entre lectures de sortie vaut 411 839 cycles contre 411 640. La première
boucle dure 35 865 cycles contre 33 582. L’écart de 2 283 cycles dépasse
largement celui des durées d’IRQ. Les origines des horloges diffèrent.

Validation avec `--deepeel build/deepeel` et les références inchangées
de `$HOME/measure240`. Les 19 tests Saturn et les trois tests de séries
passent. Les 30 parcours de `$HOME/dep240new` donnent 5 430 images aux
dimensions attendues sur 540..720. Seuls `config` et `scroll` changent
aux trois points de comparaison 540, 599 et 600 par rapport à
`/tmp/new240`. Le PPM de `config` à 600 est identique avec et sans sonde.
Sur les sept animations, seul le décalage diagnostique de `scroll`
change (+3 → +1). Les 181 images divergent toujours à phase nulle.
Pour `gridscroll`, 157 images divergent avec 30 changements contre 60.

Avec le BIOS US, le transfert passe de 638 à **649** trames neutres.
Le contrôle `saturn_240p_info.py` vérifie ce nouveau point de transfert
et l’égalité exacte aux trames absolues 1649 et 1650 (1000 et 1001
après transfert), sans déplacer les entrées ni changer le SHA-256 attendu.

#### Correction VDP2 — résolution verticale (m0boy `ec8d30b`)

Le front VBlank, la borne HBlank et le calcul du prochain VBlank par le
SMPC suivent désormais VRES dans TVMD. Le test `saturn_hblank` vérifie
les IRQ et le bit 3 à chaque ligne sur un champ de 224 lignes, de 240
lignes et de 240 lignes en double densité. Les changements de mode en
cours de champ et le mode 256 lignes restent à vérifier.

Mesure après correction sur `config` avec le même pad :

| PC | Tours | Première lecture | Lecture de sortie | Bit 3 |
|---|---:|---:|---:|---|
| 060052DA | 1 195 | 60 890 757 | 60 926 715 | 1 → 0 |
| 060052E2 | 13 721 | 60 926 738 | 61 338 555 | 0 → 1 |

La durée entre les deux lectures de sortie passe de 384 390 à
411 840 cycles (Ymir 411 640). Le transfert de 915 tours entre les
boucles laisse le total inchangé à 14 916. Les trois intervalles avec
IRQ restent à 138, 96 et 151 cycles et le tour ordinaire à 30 cycles.
Les sondes temporaires ont été retirées. Aucun décalage n’a été appliqué.

Validation après reconstruction : 19/19 tests Saturn, 3/3 tests de
séries et `saturn_240p_info.py` verts. Les 30 parcours ont été rejoués
avec `--series 540 720`. Dimensions vérifiées sur les 5 430 PPM, aucune
différence aux trames 540, 599 et 600 par rapport à `/tmp/new240`.
Les six décalages du tableau restent identiques. Pour `gridscroll`,
157 images divergent sur 181 et les changements restent à 30 contre 60.

#### Mesure de config avant correction VDP2 — boucles SH-2

Sur l’ISO indiquée ci-dessous, les deux boucles lisent TVSTAT par
`MOV.W @(4,R2),R0` puis testent son bit 3. La dernière lecture de
chaque boucle quitte le test sans incrément. Il faut donc retrancher
deux au total des lectures pour retrouver le compteur affiché.

Pour reproduire la mesure, tracer le maître avant instruction, avec PC,
opcode et cycle (`*m_currCount + m_cyclesExecuted` dans le rappel
`ExecuteInstruction` de Ymir, `state.cycles + owed` à `execute:` dans
m0boy). Relever la valeur du bus à 25F80004 ou R0 avant TST, ainsi que
les interruptions acceptées. Comparer les écarts entre lectures au
même PC. Les compteurs absolus ont des origines différentes (BIOS et HLE).

Dans Ymir, avec le pad absolu de config et la région par défaut, deux
rejeux donnent les mêmes mesures. Le premier tour de chaque boucle dure
34 cycles, dont 22 pour la lecture. Un tour ordinaire dure **32 cycles**.

| Instruction | Cycles Ymir | PC première / seconde boucle (préfixe 0600) |
|---|---:|---|
| MOV.W TVSTAT | 20 | 52DA / 52E2 |
| TST #8,R0 | 2 | 52DC / 52E4 |
| BF pris ou BT/S pris avec MOV #0,R0 | 3 | 52DE / 52E6 |
| MOV.L @(40,R15),R1 | 1 | 53D6 / 53E0 |
| ADD #1,R1 | 2 | 53D8 / 53E2 |
| MOV.L R1,@(40,R15) | 1 | 53DA / 53E4 |
| BRA avec NOP | 3 | 53DC / 53E6 |

Les trois intervalles atypiques hors premier tour coïncident avec les
interruptions Ymir. Après la lecture 1 045, vecteur 41 à 060053D8
(172 cycles entre lectures). Dans la seconde boucle, après les lectures
26 et 12 856, vecteurs 47 à 060053E4 et 40 à 060052E4 (112 et 174 cycles).
Les durées incluent le reste du tour.

| Moteur et PC | Tours | Lectures | Première lecture | Lecture de sortie | Bit 3 |
|---|---:|---:|---:|---:|---|
| Ymir 52DA | 1 045 | 1 046 | 504 420 840 | 504 454 422 | 1 → 0 |
| Ymir 52E2 | 12 856 | 12 857 | 504 454 446 | 504 866 062 | 0 → 1 |
| m0boy 52DA | 2 110 | 2 111 | 60 863 303 | 60 926 711 | 1 → 0 |
| m0boy 52E2 | 12 806 | 12 807 | 60 926 734 | 61 311 101 | 0 → 1 |

Dans m0boy, le tour ordinaire dure **30 cycles** dans les deux boucles.
Les seules exceptions suivent les IRQ 1 à 060052DC (tour 2 110, 138 cycles),
7 à 060052E2 et 0 à 060052E4 (seconde boucle, tours 8 et 12 806,
96 et 151 cycles). Le PPM de la trame 600 instrumentée est identique à
celui de la campagne initiale après 9f99ab3.

Les deux cycles manquants par tour correspondent aux dépendances MOV.W
→ TST et MOV.L → ADD. Dans `sh2.c`, le chemin natif appelle la même
fonction `sequential` que l’interpréteur. Le calcul commun part d’un
cycle pour ces opérations, sans pénalité de dépendance. Le raccourci
`wait_loop` ne couvre pas ces corps déportés (limite de six instructions).

**Autre cause indépendante à traiter.** Entre les deux lectures de
sortie, il s’écoule 384 390 cycles dans m0boy et 411 640 dans Ymir.
Dans `saturn_devices.c`, le front VBlank de m0boy est fixé à
224 × 1 716 = 384 384 cycles alors que `saturn_vdp.c` rend 240 lignes.
Cela explique la durée active trop courte. Les 63 408 et 33 582 cycles
de la première boucle mesurent seulement la portion de VBlank restante
à l’entrée du test. Le compteur total masque une compensation partielle
entre les deux boucles (+1 065 et −50 tours).

### Reprise 240p — parcours automatisé du menu Saturn

Depuis memscan, avec l’ISO de janvier 2024 (SHA-256
`a68203d399e8a1e84e1865bdc6158f6dc2bd952ab64d3048f963a3de9fb99139`) :

```sh
python3 tools/saturn_240p.py ../m0boy/roms/saturn/240p/240pSuite.iso /tmp/check240 --jobs 6
```

Le parcours initial en HLE Vulkan atteint les 30 écrans. On compte 11
mires de couleur, 3 de géométrie, 11 parcours vidéo (Scroll exige une
validation supplémentaire pour chaque axe), 2 tests matériels, la
configuration, les crédits et l’aide. Ce binaire ne propose pas de menu
audio sur l’écran principal. Chaque dossier contient le pad natif, le
journal et les captures 540, 599 et 600. Pour isoler une entrée, ajouter
`--case checker`, par exemple. Le contrôle de format attend 320 × 240,
sauf l’aide en 352 × 240. Les sous-modes accessibles une fois dans une
mire ne sont pas tous couverts par cette visite.

Entre 599 et 600, les 76 800 pixels du damier s’inversent, le défilement
horizontal modifie 37 998 pixels et le vertical 41 622.

#### Reprise après m0boy 9f99ab3

Le moteur compte désormais 20 cycles pour les lectures VDP2 hors cache
dans la fenêtre 25E00000..25FBFFFF et trois pour un branchement
inconditionnel avec son instruction retardée. Le test `saturn_hblank`
contrôle les deux alias de lecture et le coût de BRA avec NOP.
Les 19 tests de `ctest --test-dir build-nolto -R '^saturn_' --output-on-failure`
passent. Après reconstruction de deepeel, les 30 parcours ont été rejoués.
26 paires 599–600 sont inchangées. Sur les quatre autres :

- **config** passe à 14 916 tours pour 13 901 dans Ymir. Écart résiduel
  de 1 015. Prochaine mesure : tracer les dépendances lecture/utilisation
  du SH-2. Ymir facture notamment un cycle à TST immédiat après MOV.W
  vers R0 et à ADD après MOV.L vers R1 (SH2::WritebackCycles).
- **scroll**, **vertical**, **credits** correspondent désormais sur
  540..720 à δ=+3,+1,+1. À δ=0, respectivement 181, 181 et 46 images
  divergent. Les quatre autres animations gardent les résultats du
  tableau ci-dessous, y compris la dérive de **gridscroll**.

**info résolu à configuration égale**. Le pilote accepte désormais
`YMIR_AREA=4` (Amérique du Nord) sans changer sa région par défaut.
Le BIOS US 1.00a est identique des deux côtés. Le démarrage brut
`--bios` sans NVRAM reste dans le choix de langue, alors que le pilote
Ymir initialise les réglages. `--bios-handoff` initialise les réglages
et consommait alors 638 trames neutres (649 depuis d68fac5). Le test vérifie ce nombre,
puis donne au moteur le reste du même pad absolu. Les images 1000 et
1001 après transfert sont les trames absolues 1649 et 1650. Zéro pixel
différent sur les deux, empreinte SHA-256 du PPM vérifiée. Le HLE
historique garde naturellement son propre CRC.

```sh
bash tools/ymir_hwtrace/build.sh
R=../m0boy/roms/saturn
python3 -B tests/saturn_240p_info.py "$R"/240p/240pSuite.{iso,cue} "$R"/*BIOS*US*bin
```

Ne pas reprendre NiGHTS. Les sous-modes ne sont pas validés.

#### Mesures continues sur la référence m0boy fcdbd85

Les résultats ci-dessous précisent le bilan par paires conservé plus bas.
Les PPM sont comparés en entier (SHA-256), sans modifier les entrées ni
le temps émulé. Exemple pour une entrée, depuis memscan avec des dépôts
frères et le pilote Ymir déjà construit :

```sh
R=../m0boy/roms/saturn
D=$HOME/measure240
c=gridscroll
python3 -B tools/saturn_240p.py "$R/240p/240pSuite.iso" "$D" --case "$c" --series 290 720
python3 -B tools/saturn_240p_compare.py "$D" "$R"/*BIOS*US*bin "$R/240p/240pSuite.cue" --case "$c" --series 290 720
python3 -B desync/tools/frame_series.py "$D/$c/snap{:04}.ppm" "$D/$c/ym{:04}.ppm" 540 720 1050 20
python3 -B desync/tests/frame_series_test.py
```

Le mode série conserve les références avec une marge de 20 trames.
Le décalage diagnostique est constant sur les 181 trames. Les changements
comptent les transitions entre images consécutives sur les 180 intervalles.
Les dates Ymir ci-dessous soustraient le préambule de 1 050 trames.

| Parcours | Images différentes sans recalage | δ | Différentes après recalage | Changements m0boy / Ymir |
|---|---:|---:|---:|---:|
| config | 181 | — | 181 | 0 / 0 |
| info | 181 | — | 181 | 0 / 0 |
| checker | 181 | −1 | 0 | 180 / 180 |
| gridscroll | 157 | 0 | 157 | 30 / 60 |
| lag | 181 | +2 | 0 | 180 / 180 |
| timing | 178 | +2 | 0 | 180 / 180 |
| scroll | 181 | +14 | 0 | 180 / 180 |
| vertical | 181 | +12 | 0 | 180 / 180 |
| credits | 181 | +5 | 0 | 45 / 45 |

- **config**. Le littéral à 06005518 vaut 25F80000. Les boucles SH-2
  à 060052DA et 060052E2 lisent TVSTAT à +4, testent le bit 3 et
  incrémentent le même compteur en pile (+40), pendant puis hors VBlank.
  À 06005BDE ce compteur passe dans R6 pour le format `(%d)`.
  Valeurs affichées 44 789 et 13 901. L’expérience
  `DEEPEEL_SAT_BBUS_READ=19` seule ramène m0boy à 15 442.
  Ymir facture 20 cycles à la lecture hors cache (sys/saturn.cpp,
  SH2::AccessCycles). La valeur dépend aussi du coût des instructions
  et des interruptions. Ce nombre ne mesure pas directement une fréquence.
- **info**. À 600, 357 pixels sur la ligne CRC (y=48..54), 211 sur
  la zone SMPC (y=68..75), aucun ailleurs. Le HLE ne contient pas le
  BIOS US que lit le programme dans Ymir. La zone 4 du HLE et la zone 1
  de Ymir sont indépendantes de la révision du BIOS. Il reste à comparer
  avec BIOS et région identiques.
- **checker**. Changements à 430 et 429 après la transition du menu.
  Les 20 phases impaires sont équivalentes sur la fenêtre stable.
- **gridscroll**. Avec A à 394 pendant cinq trames, la grille change à
  405 puis tous les six pas contre 403 puis tous les trois. La paire
  à −3 était une coïncidence. 90 transitions divergent à δ=0.
  Pour varier la durée de validation, ajouter au premier script
  `--press 394 5 0 --press 394 N 16`. À N=1,2,3,7,10 la période reste
  6 contre 3 sur 410..450. La durée de maintien ne suffit pas à l’expliquer.
- **lag, timing, scroll, vertical, credits**. Au δ indiqué, les séries
  continues identiques jusqu’à 720 commencent respectivement à 359, 372,
  449, 463 et 325. Sur les crédits, le premier changement après la pause
  est à 368 contre 373, puis un toutes les quatre trames. Ces mesures
  isolent les divergences au démarrage sur cet intervalle. Elles ne
  déterminent pas encore quel événement interne les provoque.

#### Historique — comparaison initiale par paires

Le rejeu des **30 parcours** avec m0boy `fcdbd85` a reproduit les 30
captures finales du premier passage. La comparaison indépendante utilise
le rendu logiciel de Ymir `a15cba9`, avec le BIOS US 1.00a local et le CUE
MODE1/2048 de la même ISO. Le pilote conserve la région par défaut de
Ymir. Son écran System Information affiche Japon malgré le fichier BIOS US.
Le HLE de deepeel affiche Amérique du Nord. Ce sont des observations des
deux émulateurs.

Après la génération de `/tmp/check240` ci-dessus, depuis memscan :

```sh
bash tools/ymir_hwtrace/build.sh
python3 -B tools/saturn_240p_compare.py /tmp/check240 \
  ../m0boy/roms/saturn/*BIOS*US*bin ../m0boy/roms/saturn/240p/240pSuite.cue \
  --jobs 8
```

Le script de construction utilise les chemins locaux de Ymir avec le
correctif de sonde de bus. `YMIR_PPM_FROM` active la capture vidéo seule
dans un répertoire temporaire. Le comparateur préfixe le même pad de
1 050 trames neutres pour laisser démarrer le BIOS. Ce choix fixe le
repère du test. La colonne `changed_pixels_600` compare 600 à 1650 sans
recalage. La colonne `offset_pair` cherche le plus petit décalage absolu
δ entre −20 et +20 tel que **les deux PPM entiers** 599 et 600 soient
identiques à 1649 + δ et 1650 + δ. En cas d’égalité, le décalage négatif
vient en premier. `NA` signifie qu’aucune paire ne correspond dans cette
fenêtre. Sur un motif périodique, plusieurs phases peuvent convenir.

**21 paires identiques au repère fixé**. Les 14 mires de couleur et de
géométrie sont dans ce groupe (`pluge color ebu smpte bars bleed gray
white ire sharp conv mono grid over`), ainsi que `shadow sprite stripes
backlit diagonal pad help`. Une paire identique ne garantit ni le bon
fonctionnement des commandes, ni l’animation sur une durée plus longue,
ni les autres modes de résolution ou d’intensité.

| Entrée à reprendre | Pixels différents à 600 | δ pour la paire | Premier contrôle |
|---|---:|---:|---|
| `config` | 88 | NA | Identifier le nombre sous NTSC, zone x=44..73, y=145..151 |
| `info` | 568 | NA | Séparer le CRC du BIOS et le code de zone SMPC |
| `checker` | 76 800 | −1 | Dater la première inversion du damier |
| `gridscroll` | 14 400 | −3 | Comparer la position initiale et le pas de la grille |
| `lag` | 5 433 | +2 | Repérer le démarrage du compteur |
| `timing` | 134 | +2 | Suivre le déplacement avant le premier appui |
| `scroll` | 56 099 | +14 | Dater la première image après le choix horizontal |
| `vertical` | 46 863 | +12 | Même mesure après le choix vertical |
| `credits` | 1 776 | +5 | Dater le début du défilement du texte |

**Prochaine reprise proposée**. Ajouter `--case config` aux deux commandes
Python, identifier la source du nombre sous NTSC puis traiter `info` à région égale.
Pour les sept autres, mesurer séparément l’entrée dans le test et la
cadence avant de changer le moteur. Aucun décalage du tableau n’est
appliqué à l’émulation. Les images et fichiers pad restent hors Git.

### Reprise — précision RGB555 corrigée dans m0boy fcdbd85

Le CPU et Vulkan placent les cinq bits de chaque composante en bits 7 à 3
avant composition. La valeur maximale brute est 248. Le moteur de référence
fait ce décalage dans `rgb15_to_rgb24` de
`output/nights/ref/waterbox/ss/vdp2_render.cpp`. La palette RGB888 et les
décalages restent capables de donner 255. Mesures Vulkan sur la même capture
DSY, sans changer l’exécution ni la palette :

| Candidat / référence | RMSE avant | RMSE après | rgb_low3 / ref_low3 |
|---|---:|---:|---:|
| 1395 / 1400 | 5,1478 | 4,5593 | 2 744 / 2 744 |
| 1600 / 1600 | 6,7421 | 6,5089 | 0 / 0 |
| 1650 / 1650 | 20,8327 | 20,7269 | 0 / 0 |
| 1666 / 1700 | 14,9535 | 14,7930 | 0 / 0 |
| 1700 / 1700 | 58,3273 | 57,0655 | 0 / 0 |

Depuis `output/nights`, une fois la capture produite :

```sh
for pair in 1395:1400 1600:1600 1650:1650 1666:1700 1700:1700; do
  f=${pair%:*}
  ../../build-nolto/deepeel desync saturn-video visual3810.dsy "$f" "$f" \
    "../refk/ref0${pair#*:}.ppm" --crop-y 8
done
```

Les deux compteurs portent sur les composantes dont les trois bits faibles
ne sont pas tous nuls. Leur égalité ne garantit pas les mêmes pixels.
À 1650 avec `--cram-frame 1614`, la RMSE devient 18,3627. Le fondu reste
à examiner. Les tableaux suivants conservent les anciennes mesures.

#### 240p — deux intensités de Color Bars with Gray Scale

Dans le générateur des mires plus bas, pour `bars`, porter la longueur à
556 trames et ajouter `events.extend([(480, 16), (525, 16)])` avant la
boucle d’écriture. Capturer 470,510,555 avec `--dsy-frames 556`,
`DEEPEEL_SAT_DSY_VDP1_FB=1` et un fichier DSY à la place de /dev/null.
Les deux appuis sur A font passer le maximum de 191 à 255 puis 191.
Le minimum reste à 19. Les PPM 470 et 555 sont identiques. Pour chaque
trame, `deepeel desync saturn-video modes.dsy 510 510 snap0510.ppm`
(adapter le numéro) donne une RMSE nulle en recomposant après correction
les captures d’avant correction. Cette mire utilise la CRAM RGB888.
Ce contrôle de non-régression ne valide ni tous les modes de la suite
ni la conformité à une console. Il manque une référence indépendante.

### Reprise NiGHTS — les nuages réapparaissent avec la CRAM de 1614

À 1650, la VRAM et les registres du candidat permettent encore de rendre
les nuages. Remplacer uniquement la CRAM lors de la recomposition suffit
à les retrouver. Depuis `output/nights`, après la capture décrite plus bas :

```sh
dp=../../build-nolto/deepeel
for n in 1600 $(seq 1610 1619); do
  "$dp" desync saturn-video visual3810.dsy 1650 1650 ../refk/ref01650.ppm --crop-y 8 --cram-frame "$n"
done
"$dp" desync saturn-video visual3810.dsy 1650 1650 ../refk/ref01650.ppm --crop-y 8 --cram-frame 1614 --align
```

| CRAM | Pixels modifiés en retirant les plans | RMSE RGB |
|---:|---:|---:|
| 1600 | 35 327 | 28,8723 |
| 1613 | 27 911 | 19,0141 |
| 1614 | 26 280 | 18,4995 |
| 1615 | 24 316 | 18,6910 |
| 1619 ou 1650 | 0 | 20,8327 |

Avec la meilleure palette testée (1614), Vulkan donne 31 969 pixels non
noirs contre 31 979 en référence. L’intersection passe de 29 165 à 30 967
en descendant le candidat de trois lignes (IoU 93,89 %). Sans les plans,
la RMSE revient à 20,8327. Ce test remplace aussi les couleurs des sprites
indexés. Il ne prouve ni une avance globale de 36 trames ni un défaut du
moteur VDP2.

**Suite** — relever la CRAM de référence entre 1600 et 1700 pour comparer
le début et la durée du fondu avec ceux du candidat. Si les palettes
coïncident à 1650, contrôler la composition. Sinon, remonter aux écritures
CRAM et à leur cadence. Conserver 1666 comme témoin de pose pour 1700.
Validation après reconstruction de deepeel, 26 tests réussis sur 26 avec
`ctest --test-dir build-nolto -R "desync|saturn" --output-on-failure`.

### NiGHTS — disparition du fond à 1619

Depuis `output/nights`, avec la capture et la variable `dp` décrites plus bas :

```sh
"$dp" desync saturn-video visual3810.dsy 1617 1700 ../refk/ref01650.ppm --crop-y 8
```

Avec Vulkan, retirer les plans modifie 13 013 pixels à 1617, puis 1 157
à 1618 et zéro de 1619 à 1700. Neutraliser seulement leurs décalages de
couleur modifie encore 1 156 pixels à 1619, puis zéro de 1620 à 1700.
À 1650, la RMSE reste à 20,8327 dans les trois cas. Les nuages visibles
autour de Claris dans la référence ne réapparaissent donc pas en annulant
le décalage A (CLOFEN=7f, CLOFSL=00, COAR=fff8). Le test de palette ci-dessus prolonge ce constat. Le test synthétique de `desync_inspect`
isole un plan opaque décalé par la banque B sous un pixel de sprite.

### Reprise prioritaire du 13 décembre 2026 — VDP1 et 240p Test Suite

**Barres de couleur rétablies à la trame 486** (m0boy `892c530`).
La mire affiche sept couleurs, avec deux bandes de sens opposés sur
fond gris. Avant de conclure sur l’échelle de gris, vérifier les modes de
la mire dans la suite et comparer le même état à une référence. Les
commandes ci-dessous reproduisent la sélection et la capture sans TAS.

Pour NiGHTS, le TAS 3810M atteint Dreams sans poke avec PADLATCH dès 1300.
**Règle de reprise** — Toute divergence découverte par analyse manuelle
doit aussi pouvoir être détectée ou mesurée par `desync`. Ajouter la
mesure manquante, un test synthétique et la commande de reproduction.
Conserver les captures et les images de jeu hors Git.

#### Mesurer les couches directement dans desync

Depuis la racine, pour produire la capture avec le tampon VDP1 publié :

```sh
export DEEPEEL_TASDB=$PWD/build/tasdb
cd output/nights
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M | grep 'BizHawk 2.2.1 kind=publication id=3810' || exit 1
DEEPEEL_SAT_CD_SPEED=2 DEEPEEL_SAT_PADLATCH=1 DEEPEEL_SAT_PADLATCH_FROM=1300 \
DEEPEEL_SAT_DSY_VDP1_FB=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy visual3810.dsy --dsy-no-image --dsy-frames 1721
"$dp" desync saturn-video visual3810.dsy 1388 1410 ../refk/ref01400.ppm --crop-y 8
"$dp" desync saturn-video visual3810.dsy 1692 1692 ../refk/ref01700.ppm --crop-y 8 --align
"$dp" desync saturn-video visual3810.dsy 1650 1720 ../refk/ref01700.ppm --crop-y 8 --align
```

[La commande](#comparer-les-couches-saturn-à-une-image-de-référence)
reproduit avec Vulkan les trois lignes du tableau ci-dessous sans sonde,
ainsi que la translation (−6,+37) et le recouvrement de 37,76 % à 1692.
Le test `desync_inspect` vérifie notamment un sprite en colonne 350,
la sélection de trame, le recadrage et la translation sans rebouclage.

#### Résultat de la recherche élargie avec desync (883770ba)

**Reprendre à 1650 et 1666, puis comparer à 1700.** La pose la plus
proche de la référence 1700 apparaît à 1666 et 1667. À 1666, 6 550
pixels non noirs sont communs (6 707 côté candidat, 6 841 côté référence),
soit **93,60 %** d’intersection sur union sans translation. La RMSE
passe de 58,33 à 14,95. Ce résultat identifie une pose proche, sans
prouver une avance de 34 trames du film. Une animation peut se répéter.

Balayage de 76 trames par référence (−60 à +15), depuis `output/nights`
avec les variables de la commande précédente :

```sh
for f in 1400 1420 1440 1460 1500 1550 1600 1650 1700; do
  "$dp" desync saturn-video visual3810.dsy "$((f-60))" "$((f+15))" \
    "../refk/ref0$f.ppm" --crop-y 8
done
"$dp" desync saturn-video visual3810.dsy 1650 1650 ../refk/ref01650.ppm --crop-y 8 --align
```

| Référence | Meilleures trames | RMSE minimale | RMSE à trame égale |
|---:|---:|---:|---:|
| 1400 | 1395 | 5,15 | 31,98 |
| 1420 | 1415 | 6,55 | 10,43 |
| 1440 | 1440 | 9,64 | 9,64 |
| 1460 | 1458 | 8,09 | 9,50 |
| 1500 | 1502–1503 | 19,97 | 20,75 |
| 1550 | 1552–1553 | 10,67 | 24,21 |
| 1600 | 1600 | 6,74 | 6,74 |
| 1650 | 1650–1651 | 20,83 | 20,83 |
| 1700 | 1666–1667 | 14,95 | 58,33 |

À 1650, la référence contient **31 979** pixels non noirs, contre
**5 689** dans le candidat. Il y en a 5 616 en commun sans déplacement.
Le retrait des fonds ne modifie aucun pixel du candidat. Identifier
l’origine des zones manquantes avant d’attribuer cet écart à VDP1 ou VDP2.
Il faudrait notamment comparer la transition entre les références 1650
et 1700 avec des captures plus rapprochées. Le contrôle
`ctest --test-dir build-nolto -R 'desync|saturn' --output-on-failure`
passe les 26 tests.

#### Isolation des couches de NiGHTS après correction de la carte

Rejeu sans poke, BIOS US, `CD_SPEED=2`, `PADLATCH=1` dès 1300,
m0boy `4ee7d81`. Depuis la racine, avec le cache TASVideos local :

```sh
export DEEPEEL_TASDB=$PWD/build/tasdb
export DEEPEEL_SAT_SNAPSHOT_DIR=/tmp/ngtest/newlayers
mkdir -p "$DEEPEEL_SAT_SNAPSHOT_DIR"
cd output/nights
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M | grep 'BizHawk 2.2.1 kind=publication id=3810' || exit 1
DEEPEEL_SAT_CD_SPEED=2 DEEPEEL_SAT_PADLATCH=1 DEEPEEL_SAT_PADLATCH_FROM=1300 \
DEEPEEL_SAT_SNAPSHOT=1395,1692,1700 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-no-image --dsy-frames 1701
```

La commande produit les images complètes. Pour isoler les couches,
une sonde temporaire dans `dp_saturn_snapshot` a sauvegardé les trois
`runtime.state` avant `render_frame`. Dans `/tmp/nglayers/` si disponible,
`l.c` relit ces états (`l <frames`) et `an.py` compare les images depuis
la racine. Le rendu Vulkan complet est identique octet pour octet aux
trois captures. RMSE RGB sur 352 × 224, référence recadrée aux lignes
8 à 231. Pour masquer les fonds, mettre à zéro l’octet bas de BGON
(initialement 0005). Pour masquer VDP1, rétablir BGON et vider les
deux tampons de sprites sans redessiner.

| Trame | Référence | Complet | Sans fonds | Sans VDP1 | Pixels modifiés en retirant VDP1 |
|---:|---:|---:|---:|---:|---:|
| 1395 | 1400 | 5,15 | 11,68 | 50,39 | 19 973 |
| 1692 | 1700 | 44,34 | 44,34 | 39,69 | 6 928 |
| 1700 | 1700 | 58,33 | 58,33 | 39,69 | 10 763 |

À 1395, COAR vaut `ffb8` (−72). À 1692 et 1700, COAR vaut `fff8`
(−8), les fonds seuls sont noirs et leur retrait ne change aucun pixel.
Cela laisse ouverte la question de la composition des sprites par VDP2.
La référence 1700 contient 6 841 pixels non noirs dans le rectangle
inclusif (218,56)–(312,204), contre (205,55)–(349,178) à 1692.
Sur les masques non noirs, la corrélation sans rebouclage donne au mieux
3 774 pixels communs après translation de (−6,+37) à 1692, contre
3 424 sans translation. Le rapport intersection/union maximal reste
de 37,8 %. Un simple déplacement de l’image ne suffit donc pas.

Le moteur est dans `../m0boy/targets/saturn/runtime/`. Conserver les
sources, tests et notes entre sessions. Faire un commit par avancée
probante. Les mesures ci-dessous sont celles de l’émulateur.

#### 1. Cas minimal reproductible sans TAS

La version Saturn est dans `../m0boy/roms/saturn/240p/`. Ouvrir directement
**240pSuite.iso**. Le lecteur CUE rejette son descripteur MODE1/2048.
Depuis la racine de memscan, sans BIOS ni pad, démarrage HLE testé :

```sh
mkdir -p /tmp/saturn-240p
DEEPEEL_SAT_SNAPSHOT=60,120,240,300,360,480 \
DEEPEEL_SAT_SNAPSHOT_DIR=/tmp/saturn-240p \
build-nolto/deepeel saturn explore ../m0boy/roms/saturn/240p/240pSuite.iso \
  --dsy /dev/null --dsy-no-image --dsy-frames 481
```

**Menu rétabli à la trame 300**, sans redessin forcé. Le panneau gris
affiche les six entrées. Avant correction, seul un redessin hors ligne de
la liste VDP1 révélait le texte.

- Une sonde temporaire dans `saturn_poke`, avant le filtrage des
  registres, a relevé les écritures de la suite à `25d00002` (FBCR = 3)
  et `25d00004` (PTMR = 2). La trace MMIO après correction situe PTMR = 2
  à la trame 2 puis FBCR = 0 à la trame 3. Clockwork Knight US (3S),
  en HLE sans pad sur 601 trames, écrit également à `25d00000` et
  programme FBCR = PTMR = 2 à la trame 166. Ce contrôle porte sur les
  accès au bus, pas sur la synchronisation du film 4236M.
- Dans m0boy, les registres commencent à `05d00000`. Les deux moitiés de
  `05c80000..05cfffff` donnent accès au même tampon de dessin de 256 Kio.
  FCM (bit 1) sélectionne le mode manuel et FCT (bit 0) demande
  l’échange. Voir `output/nights/ref/waterbox/ss/vdp1.cpp` et
  `vdp1_common.h`. Le profil, les sondes deepeel et la définition
  `VDP1REG` de `../sega.saturn.memory.map/vdp1.h` suivent cette carte.
  Le test `saturn_vdp` couvre le miroir, l’alias P1 et le maintien du
  tampon avec FBCR = 2.

#### Mires vérifiées en HLE

Pour reproduire les trois parcours depuis la racine, générer les entrées
dans le répertoire temporaire puis relancer la suite pour chaque mire.
Chaque appui dure cinq trames. Le masque est un mot little-endian par trame.

```sh
mkdir -p /tmp/saturn-240p
python3 - <<'PY'
from pathlib import Path
out = Path('/tmp/saturn-240p')
for name, count in [('bars', 4), ('gray', 6), ('checker', 7)]:
    video = name == 'checker'
    events = [(255, 2), (275, 16)] if video else [(255, 16), (310, 16)]
    start = 330 if video else 355
    events.extend((start + 14*i, 2) for i in range(count))
    events.append((start + 14*count, 16))
    pad = bytearray(2*515)
    for frame, mask in events:
        pad[2*frame:2*(frame+5)] = mask.to_bytes(2, 'little') * 5
    (out / (name + '.pad')).write_bytes(pad)
PY
for name in bars gray checker; do
  dir=/tmp/saturn-240p/$name
  mkdir -p "$dir"
  DEEPEEL_SAT_SNAPSHOT=410,427,438,486,503,504,514 DEEPEEL_SAT_SNAPSHOT_DIR="$dir" \
    build-nolto/deepeel saturn explore ../m0boy/roms/saturn/240p/240pSuite.iso \
    --dsy /dev/null --dsy-no-image --dsy-pad "$dir.pad" --dsy-frames 515
done
```

- **Gray Ramp**, sélection à 438, capture à 514. Les deux rampes ont des
  sens opposés. La ligne 60 contient 32 gris de 19 à 248 sur 255.
- **Checkerboard**, sélection à 427. Les 76 800 pixels alternent entre
  19 et 255, horizontalement et verticalement. Tous changent de valeur
  entre 503 et 504.
- **Color Bars with Gray Scale**, sélection à 410. Avant correction,
  68 112 pixels noirs, 4 368 bleus `#1080ff` et 4 320 blancs à 486.
  Pour suivre les écritures, préfixer la commande de rejeu de `bars`
  avec `DEEPEEL_SAT_WATCHW=05f00000:1000 DEEPEEL_SAT_WATCH_FROM=410`.
  À 413, le SH-2 écrit 28 octets à `25f00804..25f0081f`, soit les
  entrées CRAM 513 à 519 en mode 2 (`RAMCTL=2301`).
- À 486, `BGON=0103`, `CHCTLA=100e`, `BMPNA=0002`. NBG0 utilise un
  bitmap 4 bits de largeur 1024. Les 160 premiers octets de chacune
  des 240 lignes visibles (pas de 512 octets) ne contiennent que les
  indices 1 à 7. La base de palette vaut 2 × 256 = 512. L’ancien
  calcul 2 × 16 = 32 lisait des couleurs du menu. Voir `BMPalNo` puis
  `pcco` dans `output/nights/ref/waterbox/ss/vdp2_render.cpp`.
- **Contrôle après correction** sur un même extrait des registres VDP2,
  de la CRAM et de la VRAM à 486, sans VDP1. Les rendus directs CPU
  et Vulkan sont identiques octet pour octet. Sur 320 × 240, on compte
  50 448 pixels gris `#bfbfbf` et 26 352 pixels colorés (six teintes,
  composantes 19 ou 191). Le test `saturn_vdp` fixe le cas banque 2,
  indice 1 → entrée 513. Ces observations ne valident pas la mire sur
  console ni la synchronisation du film 3810M.
- **Rejeu complet après reconstruction** dans `build-nolto` avec Vulkan.
  La capture à 486 est identique aux deux rendus isolés de VDP2. Gray
  Ramp conserve 32 gris de 19 à 248 sur la ligne 60 à 514. Checkerboard
  alterne sur les deux axes et inverse ses 76 800 pixels entre 503 et
  504. Les 18 tests de `ctest --test-dir build-nolto -R saturn` passent.

#### 2. NiGHTS — distinguer le correctif validé du travail en cours

- **Validé avant le prototype** : rétablissement du biais −16, 148 tests
  passés. Les RMSE du tableau plus bas concernent cette version uniquement.
  La carte voisine contient la correction de la table (commit local
  `3bdb032`). Ne pas réappliquer le retrait du biais de `e29d3cb`.
- **Interpolation CPU** dans `saturn_vdp.c` (m0boy `74e4aa9`) :
  arêtes et travées entières, interpolation Gouraud en deux étapes,
  échantillonnage centré en réduction, pixel voisin lors d'une transition
  diagonale. Voir `EdgeStepper`, `GourauderTheTerrible`, `VileTex` et
  `DrawLine<true,...>` dans la référence locale. Dans le test, une rampe
  rouge de 16 valeurs réduite à 8 pixels prend 1, 3, …, 15.
  Les 18 tests Saturn passent après reconstruction dans build-nolto.
  L’exécution globale de CTest a reçu SIGTERM après 18 tests sur 241.
- **Rejeu 3810M** avec BIOS US, vitesse CD 2, PADLATCH dès 1300,
  métadonnées résolues par tasdb. Dreams et l’introduction sont toujours
  atteints sans poke. RMSE RGB sur 352 × 224, référence recadrée aux
  lignes 8 à 231 incluses.

| Version de m0boy | 1400 | 1700 |
|---|---:|---:|
| Biais corrigé seul (captures antérieures) | 24,18 | 44,12 |
| Interpolation entière, ancienne carte | 23,14 | 44,44 |
| Interpolation entière et carte corrigée (`fadaebc`) | 31,98 | 58,33 |

La comparaison à trame fixe se dégrade après correction de la carte.
Pour la référence 1400, le minimum sur 1388–1410 tombe à **5,15 à
1395**. Le fondu explique donc une grande partie de l’écart apparent
sur Dreams. Pour la référence 1700, le meilleur résultat observé reste
**44,34 à 1692 et 1693** (1688–1711 sauf 1701). Ne pas appliquer un
décalage constant au film. Voir l’isolation des couches en tête de page. Les captures temporaires sont dans `/tmp/ngtest/{prototype,mapped,phase240}`.
La définition de VDP1REG est corrigée dans la carte voisine (`2111d42`).

- **Parité VDP1 CPU/Vulkan sur les tests** (m0boy `4ee7d81`).
  Le test réactivé en liant `m0boy_saturn_vulkan` échouait dès (8,8)
  sur le quadrilatère texturé avec maillage et découpage (CPU `ff104218`,
  Vulkan `ffcead6b`). Le shader suit désormais les arêtes, les travées,
  les coordonnées de texture et les dégradés entiers du CPU. Le test
  vérifie aussi le voisin des diagonales parcourues dans les deux sens
  et compare les tampons entiers. Les 19 tests Saturn passent, Vulkan
  compris (`ctest --test-dir build-nolto -R saturn --output-on-failure`).
  Si Vulkan ne démarre pas, le test est ignoré (code 77). Le rejeu sans
  fenêtre dessine toujours VDP1 sur CPU. Ce correctif ne résout donc
  pas à lui seul l’écart de l’introduction.
- À 1400, `CLOFEN=007f`, `CLOFSL=0000`, `COAR/G/B=ffd8` (−40),
  `CCCTL=0141`. Comparer la phase du fondu avec la référence sur plusieurs
  trames. Le titre et la planète sont aussi trop clairs. Ne pas ajuster
  la luminosité à la main.

#### 3. Fichiers temporaires de cette session

Sous `/tmp/ngtest/` si encore présents : `run` (depuis la racine,
`bash /tmp/ngtest/run essai`), `before/` et `after/` (biais), `metrics.py`,
`suite/`, `probe.c`, `rend`. `capture.bin` contient trois copies brutes
de `SaturnState` (8 484 808 octets chacune, NiGHTS 1400 puis 1700,
240p 300). `rend` compose les buffers existants, `rend redo` redessine
d'abord la liste et échange les buffers. Les deux écrivent `cpu0.ppm`
à `cpu2.ppm`. Recompiler le harnais après changement du moteur et ne pas
relire ces états si la structure a changé. La sonde temporaire de
`dp_saturn_snapshot` a été retirée. Pour régénérer les données, capturer
`runtime.state` juste avant `render_frame` uniquement aux trois trames
indiquées. Ne pas versionner ces états ni les images de jeu.

### Où sont les docs Sega officielles

`/run/media/m/Windows/deepeel-data/sega-docs/`

- `docs.html` : l'index des manuels (titres + liens `files/ST-….pdf`).
- `sh7604.pdf` / `sh7604.txt` : manuel SH7604 (SH‑2) présent en local.
- **Les PDF listés par `docs.html` ne sont pas copiés** : seul l'index et le
  SH7604 sont présents. Les titres utiles de l'index :
  - `ST-013-R3` + `ST-013-SP1` : VDP1 User's Manual (+ supplement)
  - `ST-058-R2` : VDP2 User's Manual
  - `ST-169-R1` : SMPC User's Manual
  - `ST-097-R5` : SCU User's Manual
  - `ST-040-R4` : Disc Format Standards Specification
  - `ST-077-R2` : SCSP User's Manual
  - `ST-202-R1` : Dual CPU User's Guide
- Ne pas chercher ces PDF ailleurs sur la machine (recherche faite). Pour
  vérifier une sémantique de registre non encore certaine, demander au
  propriétaire de copier le PDF voulu dans `sega-docs/files/`.

La memory map du propriétaire est `/home/m/dev/sega.saturn.memory.map`
(bitfields C et notes d'observation). **Règle permanente :** reporter tout
correctif applicable dans ces en-têtes, en gardant les particularités
BizHawk séparées du matériel. Ce dépôt se commit **localement seulement**
(jamais de push sans demande du propriétaire).

### Objectif

Synchroniser le TAS 3810M de NiGHTS into Dreams (US RE), enregistré sous
BizHawk 2.2.1 (69 997 trames, pad 3D port 1, pad digital port 2) jusqu'à
l'entrée en jeu **sans aucun poke**, puis obtenir un écran de jeu fidèle
(rendu VDP1/VDP2).

### État au 2026-12-13

**L'entrée en jeu sans poke est acquise** avec l'option
`DEEPEEL_SAT_PADLATCH=1` :

- `DEEPEEL_SAT_CD_SPEED=2 DEEPEEL_SAT_PADLATCH=1` : Dreams à 1400, intro
  Claris à 1700, carton « Splash Garden » à 2500 puis le niveau.
- Avec `DEEPEEL_SAT_PADLATCH_FROM=1300`, le nom du journal reste
  « NIGHTS » (sans `FROM`, le maintien du relâchement tape `AAAAAAAA`).
- En vitesse CD par défaut, le même run entre aussi en jeu, avec environ un
  écran de décalage (Dreams 1700, Splash Garden 2500).

Chaîne causale vérifiée :

1. trame 1302 : le builder `06049190` écrit `06049530="NIGHTS"` et
   `0604952c=1` ; le gestionnaire `0604936a` lit `0x06047f1e` = **B
   (0x0080)** et prend la branche qui enqueue le confirmateur `06049488`.
2. trame 1304 : le confirmateur lit le pad (le relâchement est maintenu une
   trame) et écrit `ctx[6]=1` (`pc=060494c4`, `ctx=060cb000`).
3. `ctx[6]=1` déclenche le fondu/chargement : Dreams à 1400.

C'est la même chose que forcer `DEEPEEL_SAT_POKE=060cb006:1:1310`, mais
sans poke.

Le rendu CPU de m0boy a retrouvé le biais Gouraud de la référence.
Le diagnostic antérieur sur la luminosité de Claris est invalidé.

### Pourquoi le pad était le verrou (mécanisme)

- Le décodeur d'entrée `06047e5c` est appelé **deux fois par tick logique**
  depuis le **même nœud** de liste `0x060d28e0` (`r1=060d28f0`), à ~26 000
  cycles d'écart. Le premier appel lit la réponse SMPC de la trame
  précédente (B à 1302), le second la réponse fraîche (A à 1302). Le
  gestionnaire tourne après le second : il voyait A et vidait la liste.
- Le processeur de tâches (`060451c2..e2`, 5 listes) est invoqué deux fois
  par trame paire et zéro fois par trame impaire ; la référence exécute le
  confirmateur à la trame **1303**, deepeel à **1304**. C'est une différence
  de **parité du tick de tâches**.
- `DEEPEEL_SAT_PADLATCH` : la première écriture de `0x06047f1e` dans une
  trame reste visible ; la seconde est annulée après le store et republiée
  à la trame suivante ; un **relâchement** (écriture 0) est également
  maintenu une trame. Implémentation dans `src/mach/saturn_machine.c`
  (`padlatch_*`), avec annulation au début de `run()` : elle exige le
  pas-à-pas (`fast_playback` désactivé quand l'option est posée).

### Autres corrections de la session

- **CD `Play` (0x10)** : CR1 bas + CR2 = début, CR3 bas + CR4 = fin ; bit 23
  = FAD, sinon **piste (bits 8‑15) / index (0‑7)**. NiGHTS envoie
  `1000 1100 0F00 1100` = lecture de la **piste 17**. L'ancien code prenait
  cela pour « piste 1 → fin du disque » (98 117 secteurs dans le tampon).
  Corrigé par `play_track_fad()` dans `m0boy/…/saturn_cd.c`.
- **Gouraud VDP1** : la table `CMDGRDA` de NiGHTS (lue à `grda*8`, trame
  1390) contient par exemple `1cc6 5a0f 1063 1cc6`. Dans la référence
  locale `output/nights/ref/waterbox/ss/`, `vdp1_common.h` additionne
  les composantes du pixel et de la nuance pour indexer `gouraud_lut`.
  **La soustraction de 16 est dans la table**, initialisée dans
  `vdp1.cpp:109`. Chaque canal vaut donc `clamp(pixel + nuance - 16, 0, 31)`.
  La nuance neutre est `0x4210`. La suppression du biais dans `e29d3cb`
  faisait échouer les deux contrôles Gouraud de `test_saturn_vdp`.
  Le calcul de `v1_gouraud` dans m0boy suit de nouveau celui du shader
  `vdp1.comp`. Le test couvre aussi les deux saturations simultanées.
- **Diagnostics ajoutés** : `DEEPEEL_SAT_WATCHR=ADDR:LEN` (lectures),
  `DEEPEEL_SAT_PADLATCH[=_FROM]`, `DEEPEEL_SAT_INPUTONCE`,
  `DEEPEEL_SAT_VBLANK_OFFSET`, `DEEPEEL_SAT_VDP1CMD`, ainsi que
  `PCHIT`, `WATCHVAL`, `PADLAG[=_FROM]` (m0boy).

### État de la fidélité de l'image (prochain chantier)

Deux rejeux du TAS 3810M sans poke avec la commande ci-dessous
(captures limitées à 1400 et 1700, arrêt à 1701). Le VDP1 tourne sur CPU,
Vulkan compose l’image. La référence `output/refk/ref0NNNN.ppm` mesure
352 × 240. On garde les lignes 8 à 231 incluses pour comparer les 352 × 224
pixels. RMSE sur toutes les composantes RVB, échelle 0 à 255.

| Zone | Sans biais | Biais −16 rétabli |
| --- | ---: | ---: |
| Dreams, trame 1400 | 36,27 | 24,18 |
| Claris, trame 1400 (x=248..311, y=48..195 après recadrage) | 87,74 | 41,49 |
| Intro, trame 1700 | 52,10 | 44,12 |

Le biais explique une partie de la surexposition. Le tramage reste visible
sur Claris. Le titre et la planète sont aussi plus lumineux que dans la
référence. Vérifier la phase du fondu et les registres de décalage couleur
VDP2 avant d’attribuer tout l’écart au VDP1. À 1700, le décalage de scène
limite l’interprétation du score.

- Aucune commande VDP1 avec `pmod & 0x100` (mesh) n'est émise par le jeu
  dans les trames observées : le damier ne vient donc **pas** du bit mesh.
  Pistes : interpolation/échantillonnage des texels, taille de sprite
  (scaling), dithering VDP1 (FBCR/CCCTL), mélange VDP2, ou CLUT.
- Le rendu de référence (`imgref12k.cpp`) et la capture sont sous
  `output/nights/` ; les dumps `refk/ref0NNNN.ppm` servent de vérité.

### Plan général après le diagnostic 240p

1. **Fidélité VDP1/VDP2** : reproduire le rendu de `ref01400` (Dreams) puis
   `ref01700` (intro). Isoler le damier (crop Claris), comparer texel par
   texel, vérifier la dither/mesh, le scaling, la CLUT et le mélange VDP2.
2. **Rendre PADLATCH inutile ou par défaut** : soit l'intégrer proprement
   (ordre des tâches / parité du tick) sans variable d'environnement, soit
   le documenter comme option de compatibilité. Le nom `AAAAAAAA` avec
   `FROM=0` doit être compris (le maintien du relâchement tape des A) ;
   `FROM=1300` est un contournement, pas une solution.
3. **Comparer le gameplay** au-delà de 1700 : le flux `tas1704.pad` s'arrête
   vers 1704 lignes, donc le harnais de référence s'arrête ; il faut
   l'étendre (extraire plus de trames du BK2) pour comparer 2000/2500.
4. Reporter chaque correctif final dans `sega.saturn.memory.map`
   (commit local).

### Commandes utiles

```sh
# build + tests
cmake --build /home/m/dev/memscan/build-nolto -j8
ctest --test-dir /home/m/dev/memscan/build-nolto -R saturn --output-on-failure

# rejeu qui entre en jeu sans poke (depuis output/nights)
mkdir -p /tmp/opencode/run
DEEPEEL_TASDB=/home/m/dev/memscan/build/tasdb \
DEEPEEL_SAT_CD_SPEED=2 DEEPEEL_SAT_PADLATCH=1 DEEPEEL_SAT_PADLATCH_FROM=1300 \
DEEPEEL_SAT_SNAPSHOT=1395,1400,1692,1700,2000,2500 \
DEEPEEL_SAT_SNAPSHOT_DIR=/tmp/opencode/run \
/home/m/dev/memscan/build-nolto/deepeel saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-no-image --dsy-frames 2501
```

Harnais de référence : binaire déjà construit `/tmp/opencode/imgref_cd` ;
sources `output/nights/imgref12k.cpp` + `ref/waterbox/ss/*` ; entrée
`tas1704.pad`. Les hooks `REF_CTXW`, `REF_PADR`, `REF_MODER`, `REF_BRK`,
`REF_TICKW`, `REF_CDR`, `REF_LISTPC`, `REF_DISP` sont dans
`output/nights/ref/waterbox/ss/ss.cpp` (non versionné).

### Commits de reprise

| Dépôt et branche | Commits à conserver ensemble |
|---|---|
| `deepeel` (`memscan`), `master` | `df0c2032` teste Gouraud, `b16f6c62` aligne profil, sondes et tests du bus, `31aabb61` consigne les mires et les mesures de phase. |
| `m0boy`, `main` | `74e4aa9` rétablit le biais −16 et l’interpolation entière, `fadaebc` corrige la fenêtre VDP1 et les échanges FBCR. |
| `sega.saturn.memory.map`, `master` | `3bdb032` corrige la lecture de la table Gouraud, `2111d42` replace VDP1REG à `05d00000`. |

Pour reproduire les essais, reconstruire deepeel **et les tests** avec
la version de m0boy indiquée. Les 18 tests Saturn ont réussi. La suite
globale interrompue reste à relancer.

Repères antérieurs pour le pad et le CD dans deepeel (`24cc6b4a`,
`eec0d09f`, `2ebba06e`, `2c2b8d37`) et m0boy (`1b6efb2`, `88a5770`).
La correction Gouraud remplace le comportement de `e29d3cb`.

### Pièges connus

- `DEEPEEL_SAT_CD_SPEED` change la chronologie des écrans ; ne pas comparer
  deux runs de vitesses différentes.
- PADLATCH depuis la trame 0 décale la séquence et tape `AAAAAAAA` ;
  `FROM=1300` garde « NIGHTS » mais reste un contournement.
- Forcer une durée INTBACK réaliste dans le SMPC fait dévier le boot
  NiGHTS (retour à l'écran titre) : deepeel garde ~300 cycles par défaut.
- `saturn_nvram.c` est modifié en permanence dans m0boy (préexistant, sans
  rapport) ; ne pas le commiter avec le reste.
- Ne jamais commiter de ROM ; `output/` est ignoré.

---

TASVideos (base locale, jeu 2080, soumission 6115S) indique BizHawk 2.2.1,
69 997 trames. La piste 21 du disque USA RE correspond au SHA‑1
056a0ccff111b16c3c3ff92f2962b36367813d4c. Fichiers locaux sous
`output/nights/`. Le BK2 reste intact.

Premier watch sans entrées sur la piste 1 seule, écran noir signalé.
Le CUE original contient une piste 2 MODE2/2352 avec 225 secteurs
avant INDEX 01. Le film utilise le pad 3D en port 1 et le pad numérique en port 2.
Le tag BizHawk 2.2.1 transmet X, Y, Left Shoulder, Right Shoulder dans cet ordre
à waterbox/ss/input/3dpad.cpp. Conserver cette particularité dans le lecteur BK2.

### Reprise après initialisation de la sauvegarde interne

**Le détour par l’état 3 est corrigé. La synchronisation reste à établir.**
Le profil de rejeu TAS BizHawk 2.2.1 initialise la sauvegarde interne
en mémoire vive avant le démarrage, sans toucher à un fichier de sauvegarde.
Avec le BIOS US 1.00a et le BK2 intact, le rejeu atteint les 820 trames
demandées. À 650, `BUP_Stat` renvoie 0, puis 0604CBEE reçoit 0 et
0604CCD8 reçoit 3. Les retours de SetDate à 650 et 652 valent 00F0C6C0.
Write renvoie 0 à 651. Le jeu sélectionne l’état 0x10 à 655.

| Commande de lecture | Référence locale 2.2.1 | deepeel corrigé |
| --- | ---: | ---: |
| 0x0B16 | 644 | 630 |
| 0x0253 | 679 | 655 |
| 0x12BB après 0x0253 | 693 | 671 |
| 0x4DDF, 315 secteurs | 706 | 688 |
| 0x4DDF, 275 secteurs | 708 | 707 |
| 0x1D8F | 752 | 748 |
| 0x02EA | 801 | 788 |
| 0x0263 | 818 | 807 |

Depuis `output/nights`, avec la résolution TASVideos de `run.sh` :

```sh
dp=../../build-nolto/deepeel
DEEPEEL_SAT_CHECKPOINTS=060041ee,060059ea,0604cbee,0604ccd8,060056e0,0600572c,0604cc2a,060c7484 \
  bash run.sh --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --dsy formatted.dsy --dsy-frames 820 --dsy-no-image >formatted.log 2>&1
"$dp" desync log formatted.dsy formatted.dsy --saturn-cd --only-op 10 --list 16
"$dp" desync sectors formatted.dsy *02*.bin 688 708 --domain lram
grep '^checkpoint' formatted.log | head -12
```

BIN 225 et 227 apparaissent à 697 et 698. Le décodeur Cinepak passe
par 060C7484 à 702 et 704, avant Start à 706. Prochaine vérification,
séparer le temps de lecture de 0x0B16 du temps des appels BUP. Entre
la commande et le premier retour de SetDate, on compte 20 trames
contre 25 dans la référence. Du premier SetDate à 0x0253, on en compte
5 contre 10. Garder les entrées aux trames originales.
La séparation de ces deux temps est faite dans la section suivante.

### Séparation du temps de lecture et des appels BUP

**La lecture de 0x0B16 n’explique pas le retard. L’écart se situe
après la livraison du dernier secteur, dans le rythme des rapports
du lecteur que le jeu interroge à chaque trame.** La référence
locale 2.2.1 est recompilée avec `check-ss.cpp` pour suivre le PC
0606837C, point d’entrée unique de toutes les commandes CD du jeu.
Ce PC est visité à chaque trame, pas seulement lors d’une commande :
le jeu sonde le lecteur en continu. Le relevé des LBA vient du
harness `trace.cpp` (ligne `READ trame lba`), celui des appels BUP
de `check-ss.cpp`.

| Événement | Référence locale 2.2.1 | deepeel corrigé |
| --- | ---: | ---: |
| Commande 0x1372 | 619 | 610 |
| Dernier secteur de 0x1372 | 631, LBA 4852 | 626 |
| Commande 0x0B16 | 644 | 629 |
| Premier secteur de 0x0B16 | 647, LBA 2688 | non journalisé |
| Dernier secteur de 0x0B16 | 653, LBA 2703 | 642 |
| BUP_Stat 060059EA puis SetDate | 669 | 650 |
| BUP_Write 0600572C | 670 | 651 |
| Second SetDate | 673 | 652 |
| Commande 0x0253 | 679 | 654 |

Les deux captures portent sur 820 trames. Dans la référence, la
commande 0x0B16 coûte 9 trames jusqu’au dernier secteur, puis 16
trames jusqu’à BUP_Stat. Chez deepeel, la lecture dure 13 trames
(dont 3 286 744 cycles de recherche, environ 7,3 trames, et 16
secteurs), puis 8 trames jusqu’à BUP_Stat. La lecture est donc plus
lente côté deepeel, mais le jeu rappelle BUP deux fois plus tôt
après le dernier secteur. Les appels BUP eux-mêmes tiennent dans
une trame dans les deux cas ; seul l’écart entre le premier SetDate
et le second vaut 4 trames dans la référence contre 2 chez deepeel.

L’écart vient d’avant. La commande de lecture 0x12C7 porte sur 171
secteurs (0x12C7 à 0x1371 ; CR3/CR4 portent le bit 23, donc la fin
est calculée depuis le début : 0x12C7 + 0xAB = 0x1372). La référence
l’exécute à 524 et livre
les LBA 4657 à 4827 de 527 à 594. deepeel l’exécute à 534 et la
termine à 609. `seek_time` facture treize périodes de secteur même
quand l’ancienne position vaut déjà 0x12C7 ; `StartSeek` de
BizHawk 2.2.1 en facture deux, plus un terme de distance
`abs(delta) * secteur / 600000`. La recherche à distance nulle
coûte donc environ 6,5 trames de trop et décale le début du flux.

Entre la fin du flux 0x1372 et la commande 0x0B16, la référence
attend 13 trames (631 à 644), deepeel 3 (626 à 629). Le jeu ne
compte pas un délai fixe : il interroge 0606837C à chaque trame et
lit les réponses 0x51, 0x52 et 0x53 avant d’émettre la commande
suivante. C’est ce rythme de tampon et de rapports qu’il faut
comparer, pas la durée des appels BUP.

La réponse 0x51 confirme ce point. Elle rend le nombre de secteurs
de la partition. Dans la référence, il vaut 0x2C à la trame 592,
puis perd quatre unités par palier jusqu’à zéro à 618. Chez deepeel,
il vaut 0x0A à 593 et atteint zéro dès 603. Le jeu attend donc que
ce compteur retombe à zéro
avant d’émettre 0x1372 ; le tampon de deepeel est vidé bien plus tôt
que celui de la référence.

Un essai local `seek2` remplace les treize périodes de recherche par
les deux de BizHawk 2.2.1 et le terme de distance exact. 0x12C7
commence alors à 519 contre 524 et finit à 590 contre 594, mais
0x1372 part à 590 contre 619 et 0x0B16 à 605 contre 644. Le tampon
est déjà vide : 0x51 rend zéro à 590. Cet essai n’est pas retenu.
La recherche n’est donc pas le levier ; c’est l’occupation du tampon
et le rythme de retrait qui règlent l’attente.

Depuis `output/nights`, reconstruire les deux relevés de référence
puis rejouer deepeel avec la trace CD et les points de contrôle.

```sh
g++ -pie -Wl,-Ttext-segment=0x36d00000000 -std=gnu++11 -O2 \
  -iquote ref/waterbox/ss -Iref/waterbox/emulibc -DLSB_FIRST \
  -include cstdio -include cstdarg -include cmath -include cstdint \
  -include cstring check-ss.cpp xa-ref.cpp \
  $(find ref/waterbox/ss/obj -name '*.o' ! -name bizhawk.o ! -name ss.o) \
  -o check221
g++ -pie -Wl,-Ttext-segment=0x36d00000000 -std=gnu++11 -O2 \
  -iquote ref/waterbox/ss -Iref/waterbox/emulibc -DLSB_FIRST \
  -include cstdio -include cstdarg -include cmath -include cstdint \
  -include cstring trace.cpp \
  $(find ref/waterbox/ss/obj -name '*.o' ! -name bizhawk.o) \
  -o sat221trace
./check221 ../../../m0boy/roms/saturn/*BIOS*US*bin check820.dsy *Track*.bin \
  <ref820.pad >check820.out 2>check820.log
./sat221trace ../../../m0boy/roms/saturn/*BIOS*US*bin ref820.dsy *Track*.bin \
  <ref820.pad >ref820.out 2>ref820.log
grep '^check' check820.log
grep '^READ' ref820.log
```

Le fichier `ref820.pad` contient 820 lignes, produites comme dans
`check.sh` à partir de `Input Log.txt` du BK2. Côté deepeel, la
ligne `rd begin` porte maintenant le PC et le PR de l’appelant
(m0boy `0c884e9`).

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
SATURN_CD_TRACE2=1 DEEPEEL_SAT_CHECKPOINTS=060041ee,060059ea,0604cbee,0604ccd8,060056e0,0600572c,0604cc2a,060c7484 \
  "$dp" saturn explore *cue --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy trace820.dsy --dsy-frames 820 --dsy-no-image \
  >trace820.out 2>trace820.log
grep '^rd ' trace820.log
grep '^checkpoint' trace820.log
```

Prochaine vérification, dater l’arrivée de chaque secteur dans le
tampon et chaque retrait 0x62 des deux côtés entre 520 et 620. La
réponse 0x51 de la référence doit être reproduite à partir de ces
deux événements ; il faut savoir si deepeel retire trop tôt ou
remplit trop lentement. `SATURN_CD_LOG` et la trace 0x51 instrumentée
de `xa-cdb.cpp` donnent déjà les deux suites. Ne pas déduire un
décalage du film de ces écarts.

### Comparaison de la WRAM basse avant correction de la sauvegarde

**Synchronisation non établie.** La référence locale 2.2.1 hors Waterbox
atteint 2 300 trames. Les dates ci-dessous commencent à 1, comme dans
DSY. Le BK2 reste inchangé. Le témoin modifie uniquement le flux de
manette extrait en supprimant Start à la trame 706.

| Événement | Référence avec film | Témoin sans Start à 706 | deepeel avec film |
| --- | ---: | ---: | ---: |
| Première lecture au FAD 0x0B16 | 644 | 644 | 630 |
| Lecture suivante | 679, 0x0253 | 679, 0x0253 | 1312, 0x12C7 |
| Première commande de lecture au FAD 0x4DDF | 706 | 706 | 1466 |
| BIN 225 à lram+00000 | absent de 705 à 753 | 709 | 1475 |
| BIN 227 à lram+DE000 | absent de 705 à 753 | 710 | 1476 |

Avec Start, le jeu envoie `1080 4DDF FF80 0113` à 708 puis une pause
à 710. Le rappel disque touche BIN 225 à 710, le lecteur relit le FAD
0x4DDF dès 711 et le jeu demande 0x1D8F à 752. Le rappel sert aussi
au sous-canal Q. Seule la recherche en mémoire confirme la présence
des 2 048 octets en fin de trame. Aucun passage du SH-2 maître au point
de contrôle Cinepak 060C7484 (PC interne 060C7488) sur les 2 300 trames.
Sans cet appui, les deux premiers passages surviennent à 714 et 717,
avec R13 égal à 002007D0 puis 00204364.

Depuis `output/nights`, les scripts locaux vérifient la publication via
tasdb avant chaque rejeu. Les sources instrumentées et captures restent
hors dépôt.

```sh
dp=../../build-nolto/deepeel
bash compile-xa.sh && bash runxa.sh 2300 && bash witness.sh 850
grep -E '^(cmd|data|decode)' xa-ref.log | head -15
grep '^decode' witness.log | head -2
"$dp" desync sectors xa-ref.dsy *02*.bin 705 753 --domain lram
"$dp" desync sectors witness.dsy *02*.bin 705 720 --domain lram
"$dp" desync sectors routed-long.dsy *02*.bin 1465 1481 --domain lram
"$dp" desync log routed-long.dsy routed-long.dsy --saturn-cd --only-op 10 --list 16
```

#### Points de contrôle avant la lecture de 0x0253

Sur la référence locale, après vérification de 3810M par tasdb, le script
local `bash check.sh 680` produit `check.log`. Le relevé du SH-2 maître
avant instruction utilise le PC interne moins 4, masqué à 27 bits.
Les adresses de retour sont celles identifiées dans la voie HLE plus bas.

| Trame DSY | PC | R0 | SP |
| ---: | --- | --- | --- |
| 669 | 06004BDE | 25FE00A0 | 06001F5C |
| 669 | 060056E0 après SetDate | 00F0C6C0 | 06001F9C |
| 670 | 0600572C après Write | 00000000 | 06001F9C |
| 673 | 06004BDE | 25FE00A0 | 06001F5C |
| 673 | 060056E0 après SetDate | 00F0C6C0 | 06001F9C |

#### Origine du détour par l’état 3

Le relevé avant correction (`bupcheck.log`, BIOS US 1.00a) montre à la
trame 650 un retour 2 de `BUP_Stat` sur la mémoire interne. À 06005A3A,
PR vaut 060059EA et R0 vaut encore 2 (`BUP_UNFORMAT`). Le jeu renvoie
alors 1 à 0604CBEE. Le branchement à 0604CBF4 laisse de côté 0604CC1C
et le contrôle des sauvegardes à 0604CC40. Aucun passage à 060056E0
ou 0600572C sur les 1 320 trames du relevé `hits.log`.

L’attente à 06004BDE est commune à plusieurs appels. La routine
06004BAE empile R0, PR puis treize registres. Le mot à SP + 0x38
donne le retour de l’appelant. Dans `stack.ram` à 650, on lit 0604511C
à 06001FF4 (SP = 06001FBC). La table à 06004214 associe l’état 3
à 0604510E. Dans la référence à 669 et 673, le retour est 06005608
à 06001F94 (SP = 06001F5C). À 679 le répartiteur 060041EE appelle
06050674 pour l’état 0x10.

Dans le tag 2.2.1, `waterbox/ss/ss.cpp` remplit les 64 premiers octets
utiles de la mémoire interne avec quatre répétitions de
`BackUpRam Format`. La cartouche est une variable distincte. À 668,
avec sélection automatique (`status.log`), les mots à 060CB048 et
060CB04A valent 3 et 3. Sans cartouche (`none.log`, `Init(1,0,1,1)`),
ils valent 3 et 0. Dans les deux cas, le jeu passe à 0604CCD8 puis
demande 0x0253 à 679. Les scripts locaux `stack.sh 680`, `mode.sh 680`,
`status.sh 680` et `none.sh 760` vérifient 3810M avant le rejeu.

### Reprise après routage XA

**Le rejeu atteint les 1 700 trames demandées. Synchronisation non établie.**
Le BIOS US 1.00a, le CUE complet et le BK2 sans décalage sont conservés.
La correction de m0boy (`62e66a2`) se trouve dans `../m0boy/targets/saturn/runtime/saturn.h`
et `saturn_cd.c`. Recompiler deepeel et ses tests ensemble car la taille de
`SaturnCd` change. Les champs sont reportés dans
`../sega.saturn.memory.map/cdblock.h` (`3e2ecb4`).

À f1465 (DSY 1466), NiGHTS configure le mode 0x41 sur deux filtres.
Le filtre 0 accepte le fichier XA 1 sur 315 secteurs depuis 0x4DDF.
Le filtre 1 accepte le fichier 2 sur 273 secteurs depuis 0x4DE1.
La commande `4603 0001 0000 0000` relie la sortie négative du premier
au second. Les partitions 0 et 1 partagent 200 blocs. Les commandes de
comptage, de calcul de taille, de consultation, de transfert et de
suppression utilisent maintenant la partition indiquée dans CR3.
Le test `saturn_cd` entrelace deux fichiers et vérifie aussi le rejet
hors plage et la suppression indépendante. Le transfert reste limité
à 2 048 octets par secteur.

Depuis `output/nights`, avec la base locale TASVideos à jour, les commandes
suivantes reproduisent la capture et le diagnostic.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M | grep 'BizHawk 2.2.1 kind=publication id=3810' || exit 1
DEEPEEL_SAT_PC=1 SATURN_CD_TRACE2=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy routed-long.dsy --dsy-frames 1700 --dsy-no-image 2>routed-long.log
"$dp" desync log routed-long.dsy routed-long.dsy --saturn-cd \
  --only-op 40 --only-op 42 --only-op 44 --only-op 46 --only-op 30 \
  --from-a 1465 --from-b 1465 --list 16
"$dp" desync routed-long.dsy xa.dsy --domain wram --from 1465 --show 1
"$dp" desync routed-long.dsy ref.dsy --domain wram --from 1700 --show 1
```

Les deux captures locales `firstxa-long.dsy` et `routed-long.dsy` sont
identiques octet pour octet sur les 1 700 trames.

Par rapport à l’ancienne capture `xa.dsy`, la WRAM haute diverge à
f1476 dans la fenêtre commençant à f1465. Le lecteur termine les 315
secteurs à f1600, FAD suivant 0x4F1A. À f1700, le PC vaut 060BF894 et
270 253 octets de WRAM haute diffèrent de `ref.dsy`. Prochaine vérification,
dater les premières lectures XA et les premiers décodages dans la référence
locale 2.2.1. La seule comparaison de la WRAM haute ne donne pas les dates
de livraison en WRAM basse. Ne pas en déduire un décalage du film.

### Historique après correction de la piste 2, avant routage XA

**Synchronisation non établie.** Avec le BIOS US 1.00a, le CUE complet et
le film sans décalage, le jeu lit maintenant la seconde piste. Le SH-2
s’arrête après 1 478 trames terminées. La trame DSY 1479 contient l’état
terminal. L’ancienne capture `real2000.dsy` dépassait cet arrêt parce que
le lecteur ne livrait aucun secteur de la seconde piste.

Depuis `output/nights`, après compilation de deepeel avec m0boy `dfd54ba`
ou ultérieur, reproduire avec les commandes suivantes.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M
DEEPEEL_SAT_PC=1 SATURN_CD_TRACE2=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy xa.dsy --dsy-frames 1700 --dsy-no-image 2>xa.log
"$dp" desync xa.dsy xa.dsy --from 1478 --offset-b 1 --show 1
```

La piste 1 contient 19 560 secteurs. Avec les 225 secteurs précédant
INDEX 01 de la piste 2, son premier secteur utile commence au FAD
19 935 (0x4DDF). Le lecteur omettait la longueur du premier BIN dans
les adresses des pistes suivantes et limitait les lectures à ce BIN.
Le transfert MODE2 XA Form 1 prend désormais 2 048 octets à partir de
l’octet 24. Le premier secteur commence par `FILM`. Le test
`saturn_mode2` vérifie les adresses et chaque octet pour un BIN commun
et deux BIN distincts. Le cache de démarrage tient compte du second BIN.
La lecture des fichiers séparés utilise mmap sous Unix. La prise en
charge des transferts Form 2 de 2 324 octets reste à faire.

À f1465, m0boy lance la lecture de 315 secteurs au FAD 0x4DDF.
À f1478, il en reste 306. Les deux rejeux locaux `mode2-long.dsy` et
`xa.dsy` donnent une WRAM identique sur les 1 479 états enregistrés.
Le SH-2 s’arrête sur instruction illégale à PC 00000002, PR 060C7142.
Avec les domaines `sh2` et `wram`, `desync` signale un appel nul possible
à 060C713E (`JSR @R3`, R3 nul, instruction de délai 04EE).

#### Origine de l’appel nul à la trame 1479

La trace locale du SH-2 à 060C7484 donne deux lectures du nombre de
bandes Cinepak à R13+8. Pour R13 = 002007D0, R0 vaut 2. Pour R13 =
00204364, R0 vaut 0. Le code range ce nombre à SP+36 puis le transmet
dans R4 par l’appel à 060C7716. À 060C7198, R10 prend R4−1. La boucle
à 060C71B0 parcourt 060C9DF0 + indice × 128 jusqu’à égalité avec R10.
Avec zéro bande, R10 vaut FFFFFFFF. À l’indice 3, le jeu atteint
060C9F70. Le mot à +0x40 vaut 72740000 (fin de `cpkd_sys_start`).
`desync` retrouve le chargement à 060C712E du pointeur nul à 060C9FB4.
Aucun appel neutralisé.

La capture locale `low.dsy` contient la WRAM basse au deuxième passage
à 060C7484, enregistrée comme domaine `wram` dans une capture séparée.
Depuis `output/nights`, le binaire de diagnostic local permet de vérifier
les correspondances exactes de 2 048 octets.

```sh
./diag desync sectors low.dsy *02*.bin 1479 1479
```

Les indices BIN sont relatifs au fichier, préintervalle compris.
Les secteurs 227 et 230 du fichier XA 2 apparaissent aux offsets 0x1000
et 0x2000 du tampon vidéo. En concaténant seulement les données des
secteurs XA 1 (octets 24 à 2071 des 315 secteurs depuis l’indice 225),
on obtient à 0x4364 `0100030c014000b800020000`, soit deux bandes.
La RAM observée contient des zéros à cet endroit.

Avant la correction, les commandes de filtre levaient ESEL sans
configurer le routage et tous les secteurs rejoignaient la même file.

#### Essai de délai CD avant la correction de la piste 2

Une variante locale `seekplay-long.dsy` remplace le délai initial des flux
par 256 000 unités, quatre périodes de secteur (positionnement et mise en
tampon) et un terme de distance inspiré de BizHawk 2.2.1. Le LBA 4657
apparaît à f526 contre f527 dans la référence et f542 auparavant. Le LBA
16 arrive quatre trames trop tôt. À f1700, il reste 236 700 octets
différents contre 236 708 auparavant. Ce réglage expérimental n’a pas
été retenu. `desync timeline` accepte désormais les journaux vides
non sélectionnés lors de la comparaison de la WRAM.

### Historique du 12 décembre 2026 avant correction de la piste 2

**Privilégier le BIOS US 1.00a pour comparer avec la référence.** La capture
`real2000.dsy` atteint 2 000 trames sans arrêt. La synchronisation du film
reste à établir. Depuis `output/nights`, sans forcer l’émulateur ni décaler
le film, reproduire avec les commandes suivantes.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M
"$dp" saturn explore *cue --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy real2000.dsy --dsy-frames 2000 --dsy-no-image
"$dp" desync real2000.dsy ref.dsy --from 500 --domain wram
```

Le CUE suffit désormais pour résoudre 3810M via la piste 21. Le repli
sur les autres fichiers requiert un identifiant explicite, ici déduit du
répertoire du film. Le vieux script `run.sh` force encore la source.

| Trame commune | Octets différents en WRAM haute sur 1 Mio |
| ---: | ---: |
| 461 | 92 |
| 500 | 19 |
| 501 | 3 085 |
| 600 | 8 356 |
| 1 700 | 236 708 |

#### Transferts CD aux trames 490 à 550

Depuis `output/nights`, avec les variables ci-dessus, comparer les fins de
trame sans décalage. La plage est inclusive.

```sh
for f in real2000 ref; do
  "$dp" desync sectors "$f.dsy" *01*.bin 490 550
done
SATURN_CD_TRACE2=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy cd550.dsy --dsy-frames 550 --dsy-no-image 2>cd550.log
```

`desync sectors` cherche à chaque position de `wram` les 2 048 octets
utiles d’un secteur MODE1/2352 de la première piste (1 Gio maximum).
Il ignore les secteurs entièrement nuls et les contenus déjà présents au
même endroit à la trame précédente. Les LBA sont relatifs au début du
fichier, avec FAD = LBA + 150. Plusieurs secteurs peuvent correspondre.

| LBA | Décalage WRAM | Référence | deepeel | Retard en trames |
| ---: | ---: | ---: | ---: | ---: |
| 16 | 0x66618 | 497 | 497 | 0 |
| 24 | 0x66618 | 503 | 507 | 4 |
| 4657 | 0x02000 | 527 | 542 | 15 |
| 4658 | 0x02800 | 527 | 542 | 15 |

Une correspondance ne prouve pas une lecture. Par exemple, le LBA 18350
contient 2 047 zéros et correspond à la WRAM à +0xff012 en trame 511
de la référence, sans lecture de ce secteur dans la fenêtre. Un tampon
réécrit plusieurs fois pendant une trame masque aussi des lectures.

Sur les 61 trames de 490 à 550, `desync --domain wram` retrouve à l’identique
la WRAM de chaque capture initiale dans son propre rejeu instrumenté
(`real2000.dsy` contre `cd550.dsy`, `ref.dsy` contre `trace.dsy`).

Dans la référence locale, `trace.cpp` journalise le numéro de trame avant
`FrameAdvance` et le LBA de chaque appel du lecteur dans `SetCDCallbacks`.
Le journal `trace.log` montre les requêtes des LBA 20 à 24 aux trames
500 à 502, puis 4645 à 4656 entre 506 et 511. Ces appels incluent les
demandes de sous-canal. Côté m0boy, `cd550.log` montre les flux FAD
0xaa (5 secteurs) de f498 à f506, 0x12bb (12 secteurs) de f508 à f520,
puis 0x12c7 (171 secteurs) dès f534. Le compteur interne du lecteur et
la capture en fin de trame ont des points de mesure différents.

Hypothèse initiale, isoler le délai de positionnement de BizHawk 2.2.1.
Dans le tag local, `waterbox/ss/cdb.cpp` initialise le compteur à 256 000
puis ajoute deux périodes de secteur et un terme de distance dans
`DRIVEPHASE_SEEK_START`. Le modèle courant de `saturn_cd.c` utilise
treize périodes dans `seek_time`. Comparer aussi les phases suivantes
et le démarrage BIOS avant de modifier le profil de rejeu. Aucun décalage
global du film ne rend compte des trois retards observés.

#### Voie HLE sans BIOS

Les tests `saturn_dmac`, `saturn_pad` et `saturn_hle` passent, y compris le
29 février et le 1er mars 1980. La capture `film.dsy` franchit `SetDate`
puis s’arrête pendant la même trame dans `BUP_Write`. La trame DSY 1425
est l’état terminal après 1 424 trames terminées. PC = 0007D708,
PR = 0600572C, R4 = 0, R5 = 06001FA8, R6 = 002FF100, R7 = 0.
Le descripteur indique `NIGHTS___01`, 1 856 octets. Il reste à gérer
l’écriture et la relecture cohérente de la sauvegarde.

```sh
"$dp" desync film.dsy film.dsy --from 1424 --offset-b 1 --show 1
```

Le diagnostic CHCR1 a été reproduit sur les 570 comparaisons de `base.dsy`.
Journal de version et reports dans SH2.md, BIOS.md et smpc.h effectués.
L’ordre physique des gâchettes reste à vérifier.

### Historique avant la reprise

Aucune synchronisation complète établie. Modifications locales non commitées.
Ne pas embarquer les modifications concurrentes GB/VBA ni saturn_nvram.c.

- m0boy, saturn_image.c accepte la piste 2 MODE2 dans la TOC. Seule la
  première piste fournit des données. saturn.h et saturn_devices.c exposent
  INTBACK 0x16, X Y R L puis le pad numérique. Le lecteur de deepeel
  transporte les axes par une table indexée par trame. Vérifier les
  gâchettes et les documents Sega locaux avant de généraliser.
- Le premier blocage est une attente de CHCR1 à 0602B538. NiGHTS arme
  le canal avant DMAOR.DME. Dans m0boy/sh2.c, une écriture longue de
  DMAOR avec DME relance l'examen des deux canaux. Le jeu dépasse
  maintenant ce point. Depuis output/nights, reproduire le diagnostic
  sur la capture initiale avec
  `../../build-nolto/deepeel desync base.dsy base.dsy --from 30 --offset-b 1`.
  La nouvelle détection retrouve le PC et FFFFFF9C sur les 570 trames
  identiques. Ajouter la note de version au journal GB.
- Le deuxième watch, CUE et film sans décalage, s'arrête à 1424,
  PC 0007D714, PR 060056E0 (watch.log). Entrée 10 de la table BUP,
  BUP_SetDate, ajoutée dans m0boy/sh2.c **après** la compilation des
  trois tests verts saturn_dmac, saturn_pad, saturn_hle. À tester et
  recompiler. Ajouter le cas calendrier à tests/test_saturn_hle.c et
  le diagnostic des entrées HLE BUP non traitées à desync sur état terminal.
  À 06004BDE, le drapeau 060FFC03 est réveillé à chaque trame (w.log).
- Depuis output/nights, `bash run.sh --dsy film.dsy --dsy-frames 2000 --dsy-no-image`.
  Le script résout la publication via tasdb emu sur la piste 21. La
  résolution automatique sur la piste 1 échoue. Intégrer le repli CUE.
- Référence expérimentale sous output/nights, scripts compile-ref.sh et
  runref.sh, ref.cpp, sources locales du tag 2.2.1 recompilées sous Linux
  hors Waterbox, BIOS US 1.00a, sous-canal Q synthétisé. ref.dsy contient
  1700 trames de WRAM haute. scan.py repère le chargement du code aux
  trames 242, 372 et 374. À l'offset 460, desync trouve 2483 octets
  différents entre dma.dsy trame 1 et ref.dsy trame 461. Le décalage
  BIOS et la fidélité de la référence restent à vérifier.
- Consigne permanente du propriétaire, reporter aussi chaque correctif
  applicable dans ../sega.saturn.memory.map (SH2.md, smpc.h, BIOS.md et
  bitfields associés). **Report commencé** : `c14ec59` (local seulement)
  documente le codage Play piste/index (cdblock.h), la durée INTBACK
  (smpc.h) et l'ancienne interprétation Gouraud (rectifiée depuis dans vdp1.h, commit local 3bdb032). Garder les
  particularités BizHawk séparées du matériel. Tout diagnostic manuel doit
  enrichir desync.
- Séquence d'ouverture observée avec la manette enregistrée (pads 700-1151,
  puis neutre), sans capture DSY complète (`DEEPEEL_SAT_SNAPSHOT`) : logo
  Sonic Team vers la trame 2200, puis **plusieurs vidéos d'affilée** — ville
  de Claris vers 2540-3100, NiGHTS sur fond blanc vers 5000, rue vers 7000,
  herbe vers 8000, Claris vers 9000, carton « Director » vers 10000,
  concert vers 11000. Ce qui avait été lu comme « écran titre » vers 3400
  était en réalité l'enchaînement des vidéos ; le vrai écran titre n'est
  toujours pas atteint.
- `DEEPEEL_SAT_TVMD=1` donne la chronologie d'affichage : coupure de 5411 à
  6638, puis **extinction à la trame 12448 qui ne se rétablit pas** jusqu'à
  la trame 13000 (écran noir, musique audible). `DEEPEEL_SAT_PCSAMPLE=1`
  montre les deux SH-2 toujours dans le code du jeu (PC maître 0606xxxx).
- Le journal CD (`SATURN_CD_LOG=1`) exclut un blocage de lecture : après
  12448, le flux continue (0x51 statut, 0x52/0x53 lecture de secteur,
  0x61/0x06/0x62 données) et les FAD avancent jusqu'à 12854. Le jeu décode
  donc encore un film alors que l'affichage est coupé : la panne est dans
  la remise en route de l'affichage (ou dans le mode vidéo du film suivant),
  pas dans le CD.
- La comparaison avec l'émulateur de référence (cœur Mednafen du harnais
  `imgref12k`, même BIOS et même flux de manette) a été faite : la référence
  coupe aussi l'affichage pendant 531 trames (10846→11377) puis **rallume et
  affiche l'écran titre** ; deepeel reste noir jusqu'à la trame 15000. Le
  blocage est donc propre à deepeel.
- Les journaux CD des deux côtés sont identiques pendant toute la séquence
  (même partitions 0x30/0x42/0x44/0x46/0x48, mêmes Play FAD 0x12c7 puis
  0x1372, 0x190, 0xab0, 0xc46, 0x2fd, 0x30b, 0x330, 0x335, 0x362a, 0x36e8,
  mêmes lectures 0x61/0x06/0x62). Le Pause final tombe à la trame 12854
  côté deepeel (11344 côté référence, décalage 1510) ; la référence rallume
  33 trames plus tard, deepeel jamais. Le CD n'est donc pas la cause du
  blocage, et la séquence d'ouverture est la même.
- Prochaine étape : comparer la WRAM des deux captures avec `desync`
  (`ref11k.dsy` trames 10700-11500, WRAM haute+basse ; `dep13k.dsy` trames
  1-13100) pour localiser la première trame divergente et le domaine fautif,
  puis lire la fonction fautive avec `DEEPEEL_SAT_RAMDUMP`/`DEEPEEL_SAT_WATCHW`.
  `mednafen -qtrecord` plante sur ce jeu (assertion `std::vector`), d'où le
  harnais `imgrefdsy` qui écrit un DSY3 des mêmes domaines que deepeel.
- Les captures ciblées sont dans output/nights/snaps (320x224) et
  output/nights/snaps2 (séquence longue, 5000 à 14900).
- **Rejeu du TAS (BK2 3810M) contre le cœur Mednafen 2.2.1.** Avec les
  entrées réelles du film (`tasmeta`/`check.sh` : 21 lignes de gaps de la
  piste 2 puis les axes et le masque du pad 3D), la référence atteint
  l'écran titre vers la trame 1000, la sélection de rêve vers 1400 et le jeu
  vers 1700 (captures dans output/refk). deepeel reste noir de la trame 739
  (Start) à 7000 : le TAS n'entre pas dans le jeu.
- Ce n'est pas un blocage du CD : le jeu cesse simplement d'appeler son
  pilote (PC 0606837C) après la trame 899, alors que la référence continue
  ses lectures 0x06/0x61/0x62 jusqu'au-delà de 1100. Les deux côtés
  atteignent ensuite la même attente BIOS par trame en `06004BDE`
  (sémaphore `060FFC03`, `GBR=060FFC00`), mais la référence y entre à la
  trame 923 **avec** l'affichage rallumé (BIOS `06004732`, valeur TVMD
  `8103`) après le chemin `06044EC8`/`06045100`, alors que deepeel y entre
  à la trame 904 sans jamais rallumer. La divergence est donc dans la
  branche de chargement de l'écran titre, pas dans le BIOS ni dans le CD.
- **Alignement des trames** : sur les 6 premières trames les deux WRAM sont
  identiques octet pour octet ; la table de vecteurs `06000000` est écrite
  par le BIOS une trame plus tôt dans deepeel. `DEEPEEL_SAT_CAPTURE_LINE=200`
  (et non 254) fait coïncider les trames 1 à 6 ; au-delà l'écart de phase de
  démarrage reste. La séquence de commandes CD est la même mais avance de
  quelques trames (0x12bb : +4, 0x12c7 : +10, 0x1372 : −9, 0x0b16 : −15,
  0x0253 : −25, 0x4ddf : −19, 0x0b2e : −7), cohérent avec le rythme du
  tampon (0x51) décrit plus haut.
- **Mémoire de sauvegarde** : BizHawk 2.2.1 remplit la sauvegarde interne au
  démarrage avec quatre répétitions de « BackUpRam Format » sur 0xFF
  (`ss.cpp`) ; m0boy formate désormais la sauvegarde interne de la même
  façon au power-on (`saturn_format_backup` dans `saturn_reset`). Cela ne
  suffit pas à rétablir l'écran titre mais aligne l'état de départ sur la
  référence.
- Outils ajoutés pour cette comparaison : `DEEPEEL_SAT_WATCHPC` affiche
  maintenant aussi r14/r15/GBR ; `DEEPEEL_SAT_RAMDUMP=ADDR:HEXLEN:FRAME:PATH`
  écrit une plage du bus à une trame ; le harnais de référence (`imgrefpc`,
  sources locales) échantillonne PC/PR du SH-2 maître à chaque trame
  (`DP_REF_PCSAMPLE`). Les captures `ref11k.dsy`, `deptas950.dsy` et
  `dep200.dsy` restent hors dépôt.
- **Pause CD normale** : entre 910 et 1036 la référence n'émet plus aucune
  commande CD (la dernière est `0x48` part 2 à 910, la suivante `0x44` à
  1036 avec les lectures d'écran titre). L'arrêt des commandes CD observé
  dans deepeel (dernière `0x48` à 899) n'est donc pas la cause : le jeu
  muet sur le CD pendant ~126 trames est le comportement attendu.
- **Affichage forcé** : `DEEPEEL_SAT_FORCE_DISPLAY=905` (nouveau diagnostic,
  TVMD bit 15 forcé à une trame) laisse l'écran noir jusqu'à 1200. À 1200
  les registres VDP2 montrent TVMD `8101` (affichage actif par le forçage),
  BGON `0101` (un plan activé) et des commandes VDP1 de sprite autour de
  (280,120), mais PRINA/PRINB restent à zéro : rien n'est composé. Ce n'est
  donc pas seulement l'appel d'activation d'affichage qui manque, l'image
  n'est pas prête.
- **État mémoire** : une comparaison directe de HWRAM à la trame 850 (les
  deux côtés, dump hors DSY) montre le code identique et ~82 Ko de données
  différentes, concentrées dans les tampons (0x80000+) et quelques zones
  d'état. Les captures DSY `dep200.dsy`/`reftas1.dsy` ne servaient plus de
  base fiable (base de spool et alignement différents) : de nouvelles
  captures non compressées `dep900u.dsy`/`ref900.dsy` font foi.
- **Le harnais de référence DSY n'est pas fiable** : une capture `imgrefdsy`
  relue par le lecteur DSY3 donne 718 Ko d'écart avec le dump direct de la même
  trame côté harnais ; les diffs écrits par ce harnais ne se reconstruisent
  pas. Les comparaisons d'état passent désormais par des dumps directs
  (`DP_REF_WRAMDUMP=f1,f2,...` côté harnais, DSY ou `DEEPEEL_SAT_RAMDUMP` côté
  deepeel), jamais par un `.dsy` de référence.
- **Suivi trame par trame** (deepeel en `DEEPEEL_SAT_CAPTURE_LINE=200`,
  dumps directs de référence) : trames 20 identiques ; 91 octets à 400 ; 66 à
  500 ; divergence qui s'installe ensuite dans les tampons 0x7F000-0xB9FFF
  (72 Ko constants dès 740) et dans la zone de travail BIOS 0x1000-0x1FFF
  (pointeurs 0x060FEFxx que deepeel écrit, zéro côté référence). Le code SH-2
  chargé en WRAM reste identique.
- **L'esclave n'est pas bloqué** : les deux côtés tournent dans la même boucle
  d'ordonnanceur esclave (`06005F9E..06005FA6`) et la même attente VBlank
  (`06004BDE`) ; deepeel dispatche lui aussi une tâche par trame
  (`PR=06005FDC` dès la trame 904, comme la référence). Le sémaphore
  `060FFC03` est bien alimenté : `MINIT` (`21000000`) est écrit deux fois par
  trame par le maître (`PC 0601F08E`). `DEEPEEL_SAT_PCSAMPLE` donne maintenant
  PR/GBR du maître et PC/PR de l'esclave.
- **L'initialisation de mode est bien exécutée par deepeel, mais pas son
  téléversement** : `DEEPEEL_SAT_DMALOG=1` montre qu'à la trame 900 deepeel
  exécute la même routine `06044E00` que la référence (912-921) : DMA canal 0
  de remplissage de la VRAM VDP2 (`06044F74` → `25E00000`, source fixe,
  `TCR=0x40000`), puis DMA canal 1 de la table de 288 octets vers `060FFCE0`.
  En revanche aucun accès n'atteint le bloc de registres VDP2
  (`05F80000`, surveillé par `DEEPEEL_SAT_WATCHW`) : la table n'est pas
  téléversée et TVMD reste éteint, alors que la référence arrive à `8103` à la
  trame 923. Le prochain point à instruire est donc la seconde copie DMA
  (`0602B56E`, vue aux trames 489 et 628 mais pas à 900), ou l'appel qui la
  déclenche.
- **L'ombre des registres VDP2 est correcte, son envoi manque** : le jeu
  entretient une table de 288 octets en WRAM à `060FFCE0` (premier mot =
  TVMD) ; la routine `06044E00` y copie la table du mode courant puis force
  le bit d'affichage. À la trame 910 deepeel a bien `8103` à `060FFCE0`
  (affichage demandé, mode 704 points) alors que la référence a encore
  `0101`. Mais aucun octet n'atteint le bloc de registres VDP2
  (`05F80000`/`25F80000`, surveillé par `DEEPEEL_SAT_WATCHW` de 899 à 960) :
  l'envoi de l'ombre vers les registres est l'étape manquante. C'est le DMA
  vu aux trames 489 et 628 (`060FFCE0` → `25F80000`, 0x90 unités,
  `PC 0602B56E`), absent après 900.
- **Cause trouvée : le DMA SCU vers le fichier de registres VDP2 était
  refusé.** Le gestionnaire de fin de trame (entrée `0600461A`, appelée par
  l'interruption, sauvegarde de registres complète) finit par recopier
  l'ombre `060FFCE0` vers `25F80000` avec le DMA canal 0 du SCU
  (`D0R/D0W/D0C/D0EN` à `05FE0000..`), puis met TVMD à `8103` par ce biais.
  `dma_destination()` dans m0boy autorisait la WRAM, la RAM son, le VDP1, la
  VRAM VDP2 et la CRAM, mais pas le bloc de registres `05F80000` : le
  transfert partait en « unsupported » (IRQ DMA illégale, `dma_unsupported`),
  d'où l'absence totale d'écriture vers `05F80000` et l'écran noir.
- **Correctif et preuve** : `range_contains(addr, width, SATURN_VDP2_REGS,
  0x200)` ajouté aux destinations du DMA. Le journal TVMD montre désormais
  `disp 0->1 (frame 904)` puis l'écran titre : captures à 960 et 1000 en
  704x224 avec le logo NiGHTS, « PRESS START BUTTON » et le copyright,
  identiques en contenu à `output/refk/tasref1000.png` (la référence y arrive
  vers 1000). Le jeu entre ensuite dans les menus : « Select Diary » avec
  LOAD/NEW GAME à 1400, saisie de nom (« NIGHTS ») à 1600, alors que la
  référence est déjà sur l'écran « Dreams » à 1400.
- Test de non-régression ajouté : `tests/test_saturn_scu_dma.c` vérifie qu'un
  DMA direct vers `25F80000` écrit bien TVMD (`8103`) dans le fichier de
  registres VDP2 et ne compte pas comme « unsupported ».
- Prochaine étape : l'écart restant se joue dans les menus (le TAS passe par
  la création d'un journal alors que la référence arrive directement à
  « Dreams »), donc sur l'état de sauvegarde ou la trame des appuis ; viser
  l'entrée en jeu (référence vers 1700) puis comparer l'image pixel à pixel
  avec `output/refk/tasref1700.png`.
- **La sauvegarde interne (BUP) se lit et s'écrit un octet par mot.** La
  mémoire de sauvegarde du Saturn n'expose qu'un octet de données par mot de
  16 bits : il répond sur l'adresse impaire, l'adresse paire lit `$FF`, une
  écriture d'octet sur adresse paire est ignorée et une écriture de mot ne
  garde que son octet bas (Saturnus, `ss.cpp`, branche `Backup RAM`). m0boy la
  modélisait comme un tableau linéaire de 64 Kio : le pilote BUP du jeu
  (bibliothèque recopiée en RAM à `0607C000`, table `06000354`) écrivait bien
  le journal, mais le format et la relecture échouaient, et la sauvegarde
  restait vierge. `read_bus`/`write_bus` appliquent désormais la sémantique
  matérielle (`targets/saturn/runtime/sh2.c`).
- **Preuve** : au lieu de rester au motif de formatage initial, la sauvegarde
  de deepeel contient après la trame 1000 les deux fichiers du jeu. En
  convertissant les adresses impaires en octets (vue « slot » du Saturnus), le
  contenu est identique à `output/refk/bup01000.bin` **à un octet près**
  (`0x8D7`, un horodatage), avec `NIGHTS___01` / « Score data » et
  `NIGHTS___02` / « A-life » aux mêmes blocs. Même constat à 1200 (1 octet
  d'écart) et à 1400 (3 octets). Avant le correctif, aucun octet n'était
  écrit : le journal manquait complètement.
- **Écart restant : le jeu n'affiche toujours pas le journal.** À la trame
  1400 deepeel dessine « Select Diary » avec cinq emplacements « NEW GAME »,
  alors que la référence affiche « Dreams » avec le journal NIGHTS. Ce n'est
  plus un problème de contenu de sauvegarde : à la trame 1180 les WRAM des
  deux côtés sont quasi identiques (8 octets d'écart dans `06048000..06052000`,
  des pointeurs transitoires) et la sauvegarde est la même. C'est l'étape de
  liste du jeu qui diverge : la référence construit l'entrée « NIGHTS  » à
  `06049530` entre les trames 1300 et 1400, tandis que deepeel n'accède plus du
  tout au BUP après la trame 1176 (relevé `DEEPEEL_SAT_BUPTRACE`) et ne
  construit pas cette entrée.
- **Prochaine étape** : instrumenter les appelants du constructeur de liste
  autour de `06049530` (`060491C8`, `06049524`) avec
  `DEEPEEL_SAT_CHECKPOINTS`, comparer leur exécution entre 1300 et 1400 avec
  la référence, et trouver le drapeau ou l'index qui masque le journal.
- **Commandes de reprise** (depuis `output/nights`) :

```sh
# deepeel : capture + sauvegarde à une trame
DEEPEEL_TASDB=/home/m/dev/memscan/build/tasdb \
DEEPEEL_SAT_SNAPSHOT=1400 DEEPEEL_SAT_SNAPSHOT_DIR=$PWD/snaps13 \
DEEPEEL_SAT_RAMDUMP=00180000:10000:1000:final_bup1000.bin \
  ../../build-nolto/deepeel saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-no-image --dsy-frames 1400

# référence : image + sauvegarde à une trame (imgrefbup, Backup Ram)
DP_REF_FRAMES=1400 DP_REF_BUPDUMP=1000 ./imgrefbup \
  ../../../m0boy/roms/saturn/*BIOS*US*bin /dev/null *Track*.bin < tas1704.pad
```

Les tests Saturn couvrent le correctif : `tests/test_saturn_bup.c`
(mot/octet de la sauvegarde) et le cas DMA SCU vers `25F80000` ; la suite
`ctest -R '^saturn'` est verte (18/18).
- **La liste des journaux est bloquée par l'octet d'état d'un slot.** L'écran
  « Select Diary » construit sa liste à `06049530` à partir de
  l'enregistrement de slot en RAM basse (`002FF628`, 80 octets par entrée) ;
  l'octet `+14` de cette entrée est un drapeau « en attente ». Les deux côtés
  l'écrivent à 1 au démarrage (`PC 0604A90E`, trame 649 chez deepeel / 668 chez
  la référence) puis après le scan du BUP (`PC 0607D686`, 1176 / 1296).
  La référence le remet à 0 à la trame 1300 par le callback de préparation de
  l'écran (`0604A4B8`, effacement à `0604A52A`), deux trames après l'appui A
  de la trame 1298 ; son constructeur `06049190` écrit alors « NIGHTS  » et
  le compte 1 à la trame 1301. Deepeel n'exécute jamais
  `0604A4B8` / `0604A52A` / `06049190` : l'appui A de 1298 arrive avant que
  l'écran n'écoute, la liste reste vide et le jeu ouvre la saisie de nom
  « NEW GAME ».
- **Preuve que ce drapeau est le seul verrou** : en forçant l'octet
  `002FF636` à 0 à la trame 1290 (nouveau diagnostic
  `DEEPEEL_SAT_POKE=002ff636:0:1290`), l'écran affiche la liste avec
  « NIGHTS » surligné (capture `snaps21/snap1400.png`), puis « Dreams » avec
  Claris (`snaps21/snap1700.png`), puis l'intro en vol
  (`snaps22/snap2200.png`, `snap2400.png`). Sans le poke, l'écran reste sur
  « NEW GAME ».
- **Décalage restant à instruire** : le callback de préparation n'est pas
  appelé au bon moment. Avec les trois appuis du menu décalés de +2 trames
  seulement, les callbacks `0604A4B8`/`0604A52A`/`06049190` s'exécutent (à la
  trame interne 1308) : l'écran n'écoute donc que quelques trames trop tard.
  La référence prépare la liste *avant* le fondu d'entrée, deepeel après.
  Prochaine étape : comparer l'ouverture de l'écran (fondu, file
  d'événements `0600D1FC`) et la lecture du pad trame par trame autour de
  1290-1310 pour trouver ces quelques trames.
- **Rendu** : à la trame 2400, le personnage de l'intro présente un motif en
  damier (texture VDP1) — la fidélité pixel reste à corriger une fois la
  synchronisation acquise.
- **La transition du menu est cadencée par le CD.** La première image non
  noire de l'écran « Select Diary » arrive à la trame 1301 chez la référence,
  1306 chez deepeel avec la vitesse de lecture par défaut
  (`DEEPEEL_SAT_CD_SPEED=1`, drive réel). Avec `DEEPEEL_SAT_CD_SPEED=2` (le
  débit en rafales de Saturnus) elle arrive à 1300, le callback de préparation
  `0604A4B8` s'exécute à la trame 1301 (référence 1300) et le constructeur
  `06049190` à 1303 (référence 1301) : le cadencement CD est bien le levier
  des quelques trames manquantes.
- **Mais l'appui A doit précéder l'initialisation de l'écran.** Chez la
  référence, déplacer l'appui A de la trame 1298 à 1304 fait basculer le
  résultat de « Dreams » vers la saisie de nom : le jeu mémorise l'appui et le
  consomme à l'initialisation de l'écran. Deepeel consomme l'appui
  immédiatement, dans un menu déjà actif, donc « NEW GAME » s'ouvre avant que
  la liste ne soit construite — même avec le drapeau levé par le poke et/ou
  `CD_SPEED=2`. Le prochain point est donc l'ordre lecture-pad /
  initialisation d'écran autour de 1295-1305, pas la sauvegarde.
- **Le pad arrive une trame trop tard, et c'est décisif.** Le bit A du pad
  décodé par le jeu (`GBR+$55/$57`, copies `0FEF5F/0FEF77/0FEF9B`) apparaît à
  la trame 1298 chez la référence, 1299 chez deepeel. Test croisé sur la
  référence : déplacer l'appui A de 1298 à 1299 fait basculer le résultat de
  « Dreams » vers la saisie de nom, exactement comme deepeel ; le déplacer à
  1304 donne aussi la saisie de nom. L'appui doit donc être vu à la trame
  1298, ni avant ni après.
- **La RAM basse à 1298 est identique octet pour octet** entre la référence
  et deepeel avec le cadencement CD par défaut (`low01298.bin` vs dépôt
  `deeplow1298d.bin`, 0 différence) : l'état du jeu est le même, seul le
  moment où le pad est lu diffère. C'est donc le latch du pad à la frontière
  de trame qu'il faut corriger, sans décaler le film.
- **`CD_SPEED=2` aligne le scan BUP** (1294-1295 contre 1295-1297 chez la
  référence) et les callbacks (1301/1300) mais **éloigne l'état** : à 1298 la
  RAM basse diffère alors de 24 156 octets (tas de travail), contre 0 avec le
  cadencement par défaut. Les deux leviers ne doivent pas être combinés tels
  quels : d'abord corriger le latch du pad, puis vérifier si le cadencement CD
  par défaut suffit.
- **Le pipeline d'entrée SMPC ajoute une trame.** Le jeu interroge le pad par
  INTBACK (`cmd=0x10`, `PC 060062FE`) une fois par trame. Journalisation
  (`DEEPEEL_SAT_SMPCLOG`, m0boy) : à la trame console 1297 l'INTBACK capture
  déjà le masque A (`DP_IN_B1 = 0x10`, appui du film 1298) ; le bit décodé par
  le jeu (`GBR+$55`) n'apparaît qu'à la trame 1299. Chez la référence, ce bit
  décodé apparaît à 1298. Il y a donc un cran de plus entre la capture INTBACK
  et l'écriture du pad décodé.
- **Le délai d'occupation SMPC n'est pas la cause** : le faire varier
  (300, 100, 10, 0 cycles) ne déplace pas le bit décodé de 1299.
  L'écart est dans le chemin de décodage du jeu entre l'INTBACK et
  `GBR+$55`, pas dans l'index du film ni dans la fin de commande SMPC.
- Prochaine étape : instrumenter côté référence l'INTBACK (même journal) pour
  connaître sa trame de capture, puis suivre le code de décodage autour de
  `060062FE` → écriture de `GBR+$55` pour trouver la trame en trop.
- **Côté référence, l'INTBACK est émis à chaque trame** (`PC 06006302`,
  instruction qui suit l'écriture de commande ; journal
  `REF_SMPCLOG` du harness reconstruit). Deepeel émet la même commande
  (`PC 060062FE`). En revanche l'INTBACK de deepeel capture le masque A à la
  trame 1297 alors que le pad décodé du jeu n'apparaît qu'à 1299 : le masque
  est donc appliqué une trame trop tôt *et* le chemin de décodage ajoute une
  trame. La référence, elle, décode le A à 1298.
- Autour de la transition (1295-1297), la référence émet aussi `0x1a`
  (RESDISA) puis `0x19` (RESENAB) sur le SMPC, absents du journal deepeel sur
  cette fenêtre : à vérifier avant de conclure sur l'ordre exact.
- Prochaine étape : comparer la valeur de pad *capturée* par l'INTBACK de la
  référence (instrumenter l'appareil d'entrée Saturnus), puis aligner à la
  fois l'application du masque et le décodage ; rejouer ensuite le TAS intact
  et vérifier l'écriture de `06049530`.
- **Combinaison qui franchit le menu (avec le poke de diagnostic)** :
  `DP_TAS_PAD_SHIFT=-1 DP_TAS_PAD_SHIFT_FROM=1000` (l'appui A est vu à la
  trame 1298 comme chez la référence), `DEEPEEL_SAT_CD_SPEED=2` (scan BUP à
  1294-1295 et callbacks à 1301, comme la référence) et
  `DEEPEEL_SAT_POKE=002ff636:0:1300` (le drapeau du slot est levé au moment
  de l'init de l'écran). Résultat : « Dreams » avec Claris à la trame 1400
  (`snaps combo/snap1400.png`), puis l'intro en vol (1500) et Claris debout
  (1650), comme la référence.
- **Sans le poke, le même cadrage de pad et de CD ne suffit pas** : les
  callbacks `0604A4B8`/`06049190` s'exécutent bien à 1301, mais l'appui A de
  1298 est consommé par le menu avant la préparation et ouvre « NEW GAME ».
  L'ordre lecture-pad / préparation dans la trame reste donc le verrou.
- **Comparaison pixel** : `compare -metric RMSE` entre `combo/snap1400.png`
  et la référence 1400 recadrée (offset vertical 8, 352x224) donne 0.168 ;
  côte à côte (`cmp_dreams.png`), la composition est identique mais le
  personnage de deepeel présente un **damier VDP1** sur la peau et les
  vêtements, absent de la référence. Le même damier apparaît à la trame 2400.
  C'est le défaut de fidélité à corriger (probablement dithering/trame de
  couleur VDP1).
- **Zoom sur Claris (Dreams, trame 1400)** : `output/nights/combo/snap1400.png`
  contre la référence recadrée, agrandi 4x. Deepeel rend la peau jaune vif et
  la robe orange avec un damier fin, la référence une peau brun sombre et une
  robe rouge sombre, lisses. Le damier alterne deux entrées de palette
  voisines : cela ressemble à un calcul de couleur/Gouraud VDP1 (ou au
  dithering 4x4) mal appliqué, pas à un décalage de texture. Le même écart de
  luminosité et le même damier se retrouvent à la trame 2400.
- **L'ordre préparation / consommation de l'appui est inversé.** Avec
  `CD_SPEED=8` (écran dessiné plus tôt), le callback de préparation
  `0604A4B8` s'exécute à la trame 1300, comme la référence, mais le choix
  « NEW GAME » est déjà fait vers 1295-1298 : forcer le drapeau à 1295 donne
  « Dreams », à 1300 non. La sélection de deepeel consomme donc l'appui A
  *avant* la préparation, alors que la référence la consomme après (son
  drapeau n'est levé qu'à 1300 et le choix se fait à 1301). Aucune vitesse CD
  ne rétablit cet ordre : la préparation et le choix sont tous deux liés à
  l'ouverture de l'écran, mais le tampon d'entrée est vidé avant la
  préparation chez deepeel.
- Prochaine étape : trouver qui vide le tampon d'appui (la variable modifiée
  à 1298-1299, cf. `GBR+$36/$37` et `$3A`, qui diffèrent) et le conditionner à
  l'initialisation de l'écran.

### 2026-12-13 : le verrou n'est pas la sauvegarde mais la livraison du pad

Mesures faites en comparant le harness de référence (Mednafen/BizHawk 2.2.1,
`imgref*`) et deepeel au même numéro de trame.

- **La sauvegarde est identique.** Le contenu de la BUP interne
  (`0x00180000`, 32 Kio) à la trame 1301 ne diffère que d'**un octet**
  (`0x8d7`, horodatage), à vitesse CD 1 comme 2. L'entrée de répertoire
  `NIGHTS___01 / Score data` est octet pour octet la même. La BUP n'explique
  donc pas le refus du journal.
- **La vitesse CD par défaut est la bonne.** En vitesse 1, la mémoire basse
  (`0x00200000`, 1 Mio) est **identique** à la référence à la trame 1297, et
  seule la case `002ff636` diffère à 1301 (le prepare n'a pas encore tourné).
  `DEEPEEL_SAT_CD_SPEED=2` introduit 24 156 octets d'écart (tampon CD) : ce
  n'est pas un alignement, c'est une accélération.
- **L'état du jeu est identique à la trame 1299.** Le contexte écran est en
  `0x060cb000` (pointeur chargé par les routines, pas GBR) : `r12[3]`,
  `r12[5]` (=3), `r12[13]`, `r12[15]`. Les deux exécutions concordent
  exactement à 1299, y compris le mot pad du menu en `0x06047f1e`.
- **La divergence est le pad livré deux fois.** Référence : A (`0x40`) tenu
  sur la seule trame 1299, relâché à 1300. Deepeel (vitesse 2) : impulsion
  A à 1298 (relâchée dans la trame), puis **A de nouveau tenu à 1300**. Le
  gestionnaire du journal (`0604936a` lit `0x06047f1e`, `tst #0x90`,
  `tst #0x60`) voit donc A au lieu de B à la trame 1302 : il emprunte le
  chemin `06049384` qui remet à zéro le drapeau de liste `0604952c`
  (compteur de journaux à 1 → 0). La référence voit B (`0x80`) et saute ce
  chemin ; son compteur reste à 1 et la liste survit.
- **Ordre des tâches.** Le builder `06049190` écrit le nom et met le
  drapeau `0604952c` à 1 ; dans deepeel il tourne à 1302 *avant* le
  gestionnaire qui le vide, dans la référence à 1301 *après* le
  gestionnaire de la trame. La file de tâches (`0x060d2820`, têtes
  `0x060fffa0-…b8`, runner `0600d1fc`/`0600d206`) est donc ordonnée
  différemment, conséquence du double pad.
- **Détail annexe.** Compteur `GBR+3` (`06004984`) et `GBR+$0f` : la
  référence décompte `0xfd → 0` à 1297-1299 puis repart ; deepeel le
  remet à zéro chaque trame. L'écran de la référence reste noir (affichage
  actif) de 1000 à 1390 alors que deepeel affiche « Select Diary » : le
  fondu/écran diffère aussi.

**Prochaine étape** : la lecture du bloc SMPC ne consomme pas les données
périphériques. Modéliser la consommation (le jeu relit OREG et reçoit la
même valeur une trame plus tard) pour que le A ne soit vu qu'une trame,
puis rejouer le TAS intact et vérifier `06049530`/`06049384` et l'entrée en
jeu.
- **Le flux SMPC est propre.** Lecture instrumentée des registres de sortie du
  SMPC (`0x20100021`-`0x2010002f`) côté deepeel : le pad 0 est bien un
  *3D Control Pad* (ID `0x16`, axes `80 80 00 00`), le pad 1 un digital
  (`0x02`). Les données par trame sont des impulsions d'une seule trame —
  `ff` jusqu'à 1297, `fb` (A) à 1298, `ff` à 1299-1300, `f7` (B) à 1301,
  `fb` (A) à 1302 — donc le double A vu par le jeu (variable `0x06047f1e`
  à 1298 puis 1300) vient du **décodage interne** (routine `06047e**` et
  son minuteur de répétition), pas de la livraison SMPC. La référence ne
  décode qu'une fois.
- La piste suivante est donc la tâche de décodage d'entrée (appelants de
  `06047ecc`, minuteur `06047ef8`) : elle tourne deux fois chez deepeel.
  C'est elle qui, en voyant A au lieu de B à la trame 1302, vide la liste
  des journaux.
- **Le décodage d'entrée est décalé d'une trame, pas dupliqué.** Journal des
  écritures de la variable pad `0x06047f1e` :

  | trame | référence (`06047ed2`) | deepeel (`06047ece`) |
  |---|---|---|
  | 1298 | — | `40` (A) |
  | 1299 | `00`, `40`, `40` (A) | — |
  | 1300 | `00` | `00` |
  | 1301 | `00` | — |
  | 1302 | `80` (B) | — (B vu ensuite) |

  La référence décode le A une trame après son arrivée SMPC ; deepeel le
  décode dans la trame même. Le `00` de 1300 existe des deux côtés.
  `DP_TAS_PAD_SHIFT=+1` décale le A à 1300 (une trame trop tard) sans
  corriger la suite : ce n'est donc pas un simple décalage du flux d'entrée.
- Prochaine étape : aligner la latence de lecture INTBACK (le jeu lit la
  réponse à la trame suivante chez la référence) plutôt que le flux
  d'entrée, puis vérifier que le gestionnaire `06049384` ne vide plus
  `0604952c`, que `06049530` reste écrit et que Dreams apparaît sans poke.
- **Latence SMPC d'une trame : test négatif.** Retarder d'une trame la
  réponse périphérique (le jeu lit alors le pad de la trame précédente)
  place le prepare à 1301 et le builder à 1303, mais le gestionnaire
  `06049384` tourne encore après le builder et vide la liste ; l'écran de
  la trame 1400 reste la saisie de nom. Le décalage du décodage n'est donc
  pas suffisant : c'est l'**ordre builder / gestionnaire** dans la file de
  tâches qu'il faut corriger.
- **Le poke isole la branche fautive (nouvelle mesure).** Avec
  `DEEPEEL_SAT_CD_SPEED=2` **sans décalage de pad**, forcer
  `002ff636=0` à la trame 1298 **ou** 1300 fait apparaître « Dreams » à la
  trame 1400 (`pk1300/snap1400.png`, `pk1298/snap1400.png`), sans builder
  ni gestionnaire. Un poke à 1295 ou 1302 (hors de la fenêtre de décision)
  laisse le builder `06049190` et le gestionnaire `06049384` tourner à 1303
  et l'écran reste la saisie de nom.
- **Lecture du prepare `0604a4b8`** : drapeau `r2[14]` nul →
  `r12[6]=1` et enqueue à `0604a502`, retour ; drapeau non nul →
  `r2[14]=0`, `r12[13]=1`, `r12[5]=3`, `r12[6]=0` puis enqueue du builder
  `06049140` à `0604a538`. La référence prend la branche « non nul » et
  arrive quand même à Dreams ; deepeel prend la même branche mais le
  gestionnaire `06049384` vide la liste ensuite. Le poke emprunte la
  branche « nul », d'où Dreams.
- **Cadence des tâches** : une seule IRQ SMPC (source 7) et une seule IRQ
  VBlank par trame chez deepeel, alors que la référence pulse
  `SCU_INT_SMPC` à chaque octet/nibble du transfert INTBACK. La tâche
  d'entrée de deepeel tourne une trame sur deux à cet endroit, la référence
  à chaque trame ; c'est cohérent avec la scène déjà quittée côté référence.

### Correction du cadre de mesure (trames 1290-1700)

Deux points de la section précédente étaient trompeurs et sont corrigés par
les mesures ci-dessous.

- **La vitesse CD par défaut mène bien à l'écran « Select Diary ».** Sans
  `DEEPEEL_SAT_CD_SPEED` et sans poke, la trame 1400 montre *Select Diary /
  LOAD* puis, vers 1460, la saisie de nom pré-remplie « NIGHTS ». C'est donc
  la **liste de journaux vide** qui bloque, pas l'absence d'écran. Avec
  `CD_SPEED=2`, les mêmes écrans arrivent ~20 trames plus tôt (Select Diary
  vers 1300) ; c'est cette configuration qui se rapproche de la référence.
- **Le nom est écrit.** À la trame 1360 comme à 1400, `06049530` contient
  `4e 49 47 48 54 53 20 20` (« NIGHTS  ») dans **les deux** implémentations.
  Seul l'octet de liste `0604952c` diffère : `00` chez deepeel, `01` chez la
  référence. La liste est construite puis invalidée.

#### Pourquoi la liste est invalidée

Le gestionnaire `0604936a` teste le mot pad `0x06047f1e` :

```
604936e  tst #0x90,r0      ; B (0x80) ou Start (0x10) -> saut, on garde la liste
6049370  bf  0x60493dc
6049372  tst #0x60,r0      ; A (0x40) ou C (0x20) sans 0x90 -> on vide
6049374  bt  0x604940a
...
6049384  mov.b r0,@r2      ; 0604952c = 0
```

`DEEPEEL_SAT_WATCHPC=0604936e` montre que deepeel lit **`r0=0x40` (A)** à la
trame 1302-1303, d'où l'invalidation ; la référence lit `0x80` (B) à la
trame 1302. Journal du décodeur `06047ece` à la trame 1302 (clocks
588009026 puis 588035447) : il écrit d'abord `0x80` (B, trame film 1301)
puis immédiatement `0x40` (A, trame film 1302), la frontière de trame
tombant entre les deux. Le gestionnaire tourne après la seconde écriture.

La référence, elle, décode B et exécute le gestionnaire dans la **même**
trame (1302), puis décode A seulement à la trame 1303. Deepeel décale donc
d'une trame le couple (décodage B, gestionnaire) et exécute builder et
gestionnaire dans la même trame, là où la référence les sépare (builder
1301, gestionnaire 1302).

#### Corrigé dans le runtime : décodage Play (CDDA) du bloc CD

`0606837c` émet à la trame 1173 une commande `Play` `1000 1100 0f00 1100`.
Les paramètres sans bit 23 sont un **numéro de piste/index**, pas une FAD :
`play()` les interprétait comme « piste 1 jusqu'à la fin du disque », soit
98 117 secteurs remplissant le tampon de données. `play_track_fad()` résout
désormais la piste dans la TOC (comme Mednafen `StartSeek`) et la fin sur
la piste suivante. Le test de régression Saturn reste vert ; l'écran bloqué
ne change pas, donc ce n'était pas le verrou, mais c'était une lecture
fausse.

#### Outils de diagnostic ajoutés

- `DEEPEEL_SAT_PCHIT=ADDR[,ADDR]` : nombre d'exécutions par trame de
  plusieurs PC (même en lecture rapide).
- `DEEPEEL_SAT_WATCHVAL=HEX` : journalise les écritures d'une valeur donnée.
- `DEEPEEL_SAT_PADLAG=N` / `DEEPEEL_SAT_PADLAG_FROM=F` : latence SMPC de N
  trames (0 par défaut, inactif) pour reproduire la latence de la référence.
- Côté référence : `REF_PADR`, `REF_MODER`, `REF_BRK`, `REF_TICKW`,
  `REF_CDR` (lectures du pad, du mode 3D, points d'arrêt, écritures de
  compteurs, secteurs CD lus).

#### Prochaine cible

Le verrou restant est l'**ordonnancement de la file de tâches** : faire
tourner le builder `06049190` et le gestionnaire `06049384` sur deux trames
consécutives (comme la référence) et faire lire au gestionnaire le B décodé
à la trame du film 1301. Les pistes mesurées : la cadence des appels du
décodeur `06047e5c` (deux appels groupés une trame sur deux) et le
décalage d'une trame de la chaîne prepare → builder → gestionnaire.

### Le double parcours de liste (trames 1296-2142)

- **Racine confirmée du doublon.** Le décodeur `06047e5c` est appelé **deux
  fois depuis le même nœud** (`r1=060d28f0`, nœud `0x060d28e0`) à chaque
  tick logique, à ~26 000 cycles d'écart ; le processeur de tâches
  `060451c2..e2` est lui-même invoqué deux fois par trame (2 × 5 listes).
  Le premier appel lit la réponse SMPC de la trame précédente (B à 1302),
  le second la réponse fraîche (A). Le gestionnaire `06049384` tourne après
  le second et vide `0604952c`.
- **Option de compatibilité `DEEPEEL_SAT_INPUTONCE=1`** (désactivée par
  défaut, désactive la lecture rapide) : elle saute l'appel décodeur
  dupliqué lorsque deux appels sont à moins de 100 000 cycles. Résultat
  mesuré : le builder écrit `0604952c=1` à la trame 1304 et le gestionnaire
  ne le remet à 0 qu'à la trame **2142** (au lieu de la même trame) ; le nom
  reste « NIGHTS » sans `A` parasite.
- **Il reste une barrière.** Même avec la liste valide, la saisie de nom ne
  se confirme pas : l'appel « frais » qui porte le A de la trame 1432 est
  celui que l'option saute, et le tick logique de deepeel tombe sur les
  trames paires alors que le tick utile de la référence est impair (A
  décodé à 1299, B à 1302). C'est la **parité du tick 30 Hz** qu'il faut
  aligner, pas le flux d'entrée : les décalages `DP_TAS_PAD_SHIFT`
  (±1, ±2) et les latences `DEEPEEL_SAT_PADLAG` (1-2) déplacent le
  gestionnaire avec le pad et ne changent pas la valeur lue.
- `DEEPEEL_SAT_VBLANK_OFFSET` (±5k à ±225k cycles) ne change pas la parité
  du tick (les décodages restent sur les trames paires) ; les offsets
  positifs dévient la séquence. `DEEPEEL_SAT_WATCHR=ADDR:LEN` permet de
  lire la valeur réellement vue par le gestionnaire (`0604936c` lit bien
  `0x0040` à la trame 1302 sans l'option).

### La liste de journaux rejoint la référence (option PADLATCH)

- **`DEEPEEL_SAT_PADLATCH=1` + `DEEPEEL_SAT_PADLATCH_FROM=1300`** : la
  première écriture du mot pad `0x06047f1e` dans une trame est visible
  immédiatement, la seconde (le double parcours de liste) est annulée juste
  après le store et republiée à la trame suivante. Résultat mesuré :
  - le gestionnaire `0604936c` lit **`0x0080` (B)** à la trame 1302
    (`rwatch ... -> 00000080`), comme la référence ;
  - le builder écrit `0604952c = 1` à 1302 et **aucun effacement** ne suit
    jusqu'à 1450 ;
  - à la trame 1450 : `0604952c = 01` et `06049530 = "NIGHTS  "`, soit
    exactement l'état de la référence.
- **Barrière restante : la parité du tick de tâches.** Le gestionnaire
  enqueue le confirmateur `06049488` à la trame 1302 ; deepeel l'exécute à
  la trame **1304** et il lit `0x0000` (le relâchement du pad), alors que la
  référence l'exécute à la trame **1303** et lit `A` (décodé à 1303) — c'est
  ce confirmateur qui met `ctx[6] = 1` et déclenche le fondu/chargement
  (vérifié : forcer `ctx+6=1` à 1310 fait apparaître « Dreams » à 1400).
  Deepeel exécute ses ticks de tâches sur les trames **paires**, la
  référence sur les **impaires** ; c'est le seul écart qui reste avant
  l'entrée en jeu.

### Entrée en jeu sans poke (PADLATCH)

Avec `DEEPEEL_SAT_PADLATCH=1` **sans `_FROM`** (donc dès la trame 0), le TAS
non modifié entre en jeu sans aucun poke :

- trame 1302 : le gestionnaire lit B et `0604952c` reste à 1 ;
- trame 1304 : le confirmateur `06049488` lit le A maintenu une trame
  (relâchement différé) et écrit `ctx[6] = 1` (`pc=060494c4`) ;
- trame 1400 : écran **Dreams** (Claris, NIGHTS), identique à la référence ;
- trame 1700 : introduction du niveau avec Claris ;
- trame 2500 : carton **Splash Garden**, puis le niveau.

C'est vrai en `CD_SPEED=2` comme en vitesse CD par défaut (avec un écran de
décalage dans ce dernier cas). La latence pad n'est plus nécessaire.

Reste la fidélité de l'image : le rendu VDP1 est délavé et tramé (damier),
c'est le prochain chantier.

### Cadence 640/704 après la correction (2026-12-14)

La cadence vidéo suit maintenant `TVMD.HRESO` (voir `MATERIEL.fr.md`, « Cadence vidéo dynamique »). Sur le rejeu
3810M, la référence et `deepeel` basculent tous deux en 455 points par ligne autour des trames 493-494, avec une
trame de 478 660 cycles. Avec `DEEPEEL_SAT_WATCHW=060d2880:4` et
`DEEPEEL_SAT_PCHIT=0601ef40,0600d4d0,0601ef44`, le tick utile tombe à la trame **902** côté `deepeel` contre
**908** côté référence, et la rafale de copie occupe les trames **901-902** contre **910-912**. Les deux modèles
comptent donc désormais les mêmes cycles par trame ; l'écart restant (environ six trames à l'entrée de la phase
640) vient d'une autre échéance de démarrage, pas de la longueur de ligne. Les événements d'affichage
correspondants sont 912/923 (allumage), 518/494 (extinction), 641/644, 678/692, 692/706 et 739/742 : c'est cette
séquence de chargements qu'il reste à aligner.

### Secteurs CD et bus SH-2 : origine de l'écart de chargement (2026-12-14)

Après la correction de cadence, l'écart restant a été instrumenté des deux côtés avec la livraison de chaque
secteur (`REF_SECDELIV` côté référence, `DEEPEEL_SAT_SECDELIV=1` côté runtime). Sur 932 trames, la séquence de
FAD est identique à deux exceptions près : la référence livre `a6` et `aa`-`ae` aux trames 228 et 245, le runtime
aux trames 495 et 499 ; le runtime livre 31 secteurs `4ddf`-`4dfd` aux trames 695-707, alors que la référence
n'émet la commande `1080 4ddf 013b` qu'à la trame 706 (livraison après 932). Le reste est le même flux, avec un
décalage qui passe de 2 à 15 trames.

Comparaison en cycles maîtres absolus aux mêmes commandes de lecture :

| lecture | référence | deepeel | écart |
|---|---|---|---|
| `0b16` (16 secteurs) | trame 644, 293 972 733 | trame 640, 292 254 513 | 1,7 M |
| `0253` (16 secteurs) | trame 679, 310 700 569 | trame 666, 304 337 567 | 6,4 M |
| `12bb` (12 secteurs) | trame 693, 317 030 491 | trame 678, 310 072 841 | 7,0 M |

Entre `0b16` et `0253`, le runtime exécute donc la même séquence avec environ **4,6 M de cycles maîtres en
moins**. Les pistes matérielles ont été testées :

- **DMA SCU** : deux transferts par trame à partir de la trame 640 (4096 octets vers VDP1 VRAM, 288 octets vers
  les registres VDP2), soit moins de 0,1 M de cycles sur la fenêtre ; ce n'est pas la cause.
- **Draw End VDP1** : faire varier le délai fixe de 8 000 à 100 000 cycles (`DEEPEEL_SAT_VDP1_CYCLES`, essai non
  conservé) ne déplace aucune des lectures ; le jeu n'attend pas Draw End dans cette fenêtre.
- **SCU DSP** : 49 démarrages entre les trames 76 et 207, aucun entre 640 et 700 ; hors sujet ici.
- **SH-2 esclave** : `SSHON` à la trame 492, puis **239 330 instructions par trame** jusqu'à la fin du rejeu. La
  référence fait tourner le même CPU en parallèle ; le runtime ne facture pas au maître le temps de bus partagé.

Un essai de contention scalaire (`DEEPEEL_SAT_BUS_CONTENTION=K`, K/100 cycle maître par instruction esclave)
confirme la piste :

| K | tick utile | rafale de copie | affichage 644/692/706/742 |
|---|---|---|---|
| 0 (défaut) | 902 | 901-902 | 641 / 678 / 692 / 739 |
| 45 | 906 | 906 | 648 / 685 / 700 / 739 |
| 50 | 914 | 913-914 | 654 / **692** / **706** / 741 |
| référence (mesure corrigée) | 912 | 910-912 | 644 / 692 / 706 / 742 |

À K = 50, la séquence de chargement tombe exactement sur la référence (extinction 692, rallumage 706) mais la
fin du rejeu passe 2 trames après le tick 912 ; à K = 45 elle passe 6 trames avant. La réponse est discontinue parce que la contention réelle
dépend des accès mémoire effectifs et du cache, pas du nombre d'instructions. Un coût global par accès WRAM
(`DEEPEEL_SAT_WRAM_READ/_WRITE`) a aussi été essayé : 1/1 cycle décale déjà les chargements de 25 trames et 2/1
bloque le démarrage, ce qui confirme qu'il faut modéliser le cache de données, pas facturer chaque accès.

Conclusion : le prochain chantier de fidélité est un **bus SH-2 partagé avec horodatage global et cache de
données**, comme `BusRW` de Saturnus (`ss.cpp` : +7 cycles pour une lecture WRAM non cachée, +4 pour une
écriture). Il est implémenté dans la section suivante.

### Bus partagé et cache : résultat par défaut (2026-12-14)

Le modèle de bus/cache décrit dans `MATERIEL.fr.md` est actif par défaut. Sur le rejeu 3810M instrumenté
(`DEEPEEL_SAT_WATCHW=060d2880:4`, `DEEPEEL_SAT_PCHIT=0601ef40,0600d4d0,0601ef44`) :

| mesure | avant (accès libres) | bus + cache | référence |
|---|---|---|---|
| tick utile | 902 | **908** | **912** |
| rafale de copie | 901-902 | 907-908 | 910-912 |
| affichage on/off/on | 641 / 678 / 692 | 647 / 686 / 700 | 644 / 692 / 706 |
| fin de séquence | 912 | 919 | 923 |

Le tick gagne six trames (902 → 908) mais la référence mesure **912** : deepeel conserve une avance de quatre
trames. Les comptes d'instructions de la rafale restent exacts (259 / 3200 / 14112). La fin de fenêtre est à
quatre trames (919 contre 923).

### Thread de copie : ordre relatif et avance résiduelle (2026-12-14)

Sonde `DEEPEEL_SAT_PCHIT_FETCH` (fetch des deux SH-2) sur `0601ef40`, `0600d4d0`, `0601ef44`, et
`REF_PCHIT`/`REF_PCHIT_TRACE` côté Saturnus, fenêtre 905-915 :

- **maître uniquement** : toutes les exécutions sont sur le SH-2 maître (`cpu=0`), l'esclave est à zéro ;
- deepeel : copie aux trames 907-908, de `clock=419 782 188` à `420 230 581`, puis tick à `420 258 115` ;
- référence : copie aux trames 910-912, tick à la trame **912** (`REF_TICKW`, `t=106103`) ;
- l'ordre relatif est donc le même des deux côtés : la copie précède le tick dans la même trame. Il n'y a pas
  d'inversion à corriger, seulement une avance globale.

La livraison CD situe l'origine de cette avance : l'écart passe de +1 trame à la lecture `b16` (deepeel 648,
référence 647) à -7/-8 trames à la lecture `253` (deepeel 675, référence 682-683). Entre ces deux lectures, le
jeu traite les données sans nouvelle livraison CD ; deepeel dépense environ **3,8 M de cycles maîtres en moins**
sur cette séquence. Les compteurs B-bus (`DEEPEEL_SAT_BBUSDBG`, `REF_BBUS`) montrent pourtant les mêmes volumes :
~25 000 écritures SCSP aux trames 637-640 des deux côtés, 6400 écritures VDP2 16 bits à 644-646, 2-4 écritures
VDP1 par trame. Les coûts B-bus connus ne suffisent donc pas ; l'écart restant est dans le travail CPU lui-même
(coûts d'instruction/pipeline ou contention non encore attribuée) et non dans le CD ou les DMA.

Le coût des accès B-bus facturés occupe maintenant la même horloge de bus que la work RAM ; les écritures
VDP1/SCSP par défaut ont été essayées et rejetées : elles ralentissent le rejeu de plus de 150 trames, preuve
que le volume d'accès CPU diffère encore du modèle ou que le coût doit être posté, pas ajouté à l'instruction.

### Coût des registres on-chip et SMPC (2026-12-14)

#### Registres on-chip SH7604

`read_bus` facture désormais les registres on-chip comme Saturnus (`OnChipRegRead`) : `$FE00-$FE1F` (FRT/WDT,
registres que les pilotes pollent en boucle) coûtent 11-12 cycles, `$FE60-$FE9F`/`$FEE0-$FEFF` 3, les autres 1,
et `$FFFFFF00-$FFFFFFFF` un de plus. La base d'instruction deepeel portant déjà environ deux cycles, le delta
calibré pour `$FE00-$FE1F` est **9**.

Preuve directe : la boucle d'attente du SH-2 esclave sur `FTCSR` (`06005f9e`-`06005fa4`) est un compteur de
temps pur. Elle tourne **29 916 fois par trame** avec ce coût contre **29 780** dans Saturnus (16,0 cycles par
itération, écart 0,5 %) ; sans le coût on-chip elle en faisait 68 380. C'est le premier poste de temps CPU
vérifié à moins d'un pour cent de l'oracle.

Effet sur la séquence 3810M : le tick passe de la trame 908 à **907** (référence 912), la rafale de copie de
907-908 à **906-907** (référence 910-912). L'écart n'est donc pas une erreur de débit mais une phase : le rejeu
est déjà désynchronisé et ce coût change légèrement la cadence relative des deux CPU.

#### INTBACK : SF reste occupé ~0,90 trame dans la référence

Sondes `REF_SMPCLOG`/`REF_SFLOG` (instrumentation locale hors dépôt) et `DEEPEEL_SAT_SMPCDBG` :

- la séquence de commandes est la même : un INTBACK (`0x10`, PC `06006302`) par trame, encadré aux trames
  666-673 par des paires RESDISA/RESENAB (`0x19`/`0x1a`) ;
- **référence** : INTBACK écrit phase 433 752, SF relâché trame suivante phase 388 268, soit **432 831 cycles
  (~0,90 trame)** ; la fin tombe juste après l'entrée en VBlank (phase 382 592) plus le rapport de statut ;
- **deepeel** : INTBACK écrit phase 416 260, SF relâché trame suivante phase 17 639, soit **80 039 cycles
  (~0,17 trame)**.

C'est l'origine des 7-8 trames gagnées entre les lectures `b16` et `253` : à chaque INTBACK le maître deepeel
attend ~0,73 trame de moins. Les histogrammes PC le montrent : aux trames 666-673 la référence passe 100 000 à
242 000 instructions par trame dans les sémaphores SMPC (`060055e0`, `06005770`, `060059a0`, `06005ac0`,
`06005d10`), alors que deepeel exécute déjà les tris (`0607d2e0`, `0607dcc0`) et rejoint l'attente VDP2.

Une première correction (exécuter l'INTBACK à la **prochaine entrée VBlank**, puis publier le rapport après
92+952 horloges, ce qui reproduit 432 900 cycles) a été essayée et **rejetée** : le rejeu se bloque en régime
permanent (`m=299 211` instructions maîtres par trame, plus de tick à 907). Le pilote enchaîne les commandes
CONTINUE en s'attendant à un rapport publié dans la même fenêtre VBlank ; décaler la publication casse sa machine
d'états. Il faut modéliser l'automate SMPC (rapport publié à la fin du scan, pas au dispatche) plutôt que
retarder la fin de SF.

Le tableau récapitulatif du bus/cache devient :

| mesure | avant (accès libres) | bus + cache | bus + cache + on-chip | référence |
|---|---|---|---|---|
| tick utile | 902 | 908 | **907** | 912 |
| rafale de copie | 901-902 | 907-908 | **906-907** | 910-912 |

Les comptes d'instructions de la rafale restent exacts ; l'écart restant est le temps SMPC ci-dessus.

#### Écriture du port SF et essais d'allongement de SF (2026-12-14)

Le port SF `$20100063` accepte maintenant l'écriture : elle affirme BUSY, comme `SMPC_Write` de Saturnus
(`case 0x31: SF = true`). C'est le verrou utilisé par le chargeur NiGHTS à `060062bc`-`060062c6` : attendre SF
clair, réécrire SF, puis écrire INTBACK dans COMREG. Deepeel ignorait cette écriture, donc le verrou retombait
dès la fin de la commande.

Trois modèles d'allongement de SF ont été essayés et **rejetés** sur le rejeu 3810M, chacun avec sa preuve :

1. **INTBACK dispatché à la VBlank suivante** (rapport après 92+952 horloges, SF relâché vers la phase 415 000) :
   le rejeu se bloque. `DEEPEEL_SAT_ICOUNT` montre `m=299 211` instructions maîtres par trame en régime
   permanent, `DEEPEEL_SAT_SECDELIV` s'arrête à `fad=b25` trame 657, et le tick utile n'apparaît plus.
2. **Rapport inchangé mais SF maintenu jusqu'à la phase 388 268** (la mesure Saturnus) : le gestionnaire
   `060062a0` est appelé avant la fin de SF, tourne dans sa boucle d'attente et affame le chargeur ; le tick
   n'apparaît toujours pas à la trame 1100, alors que les livraisons CD vont jusqu'à `fad=4f19` trame 835 (le
   jeu avance, mais avec ~1 trame perdue par trame).
3. **Latence INTBACK fixe de 80 000 cycles** : le tick utile se déplace à la trame 830, pas vers 912 ; la phase
   de la séquence change au lieu de ralentir uniformément.

Conclusion : la durée de SF n'est pas un levier indépendant. Le maître atteint le verrou `060062a0` à un instant
qui dépend de son propre temps d'instruction et de l'ordre des tâches ; allonger SF ne fait que faire tourner ce
verrou et affamer le chargeur. La correction restante demande l'automate d'événements SMPC complet (file de
commandes, rapport publié à la fin du scan, IRQ par octet périphérique) ou le coût d'instruction/pipeline du
maître, pas un délai sur SF.

État inchangé sur les marqueurs : tick **907**, copie **906-907**, référence 912 / 910-912.

Un quatrième modèle a été essayé après coup : **SF relâché à la phase 388 268 (mesure Saturnus) mais rapport et
IRQ SMPC publiés à la VBlank** (`active`), pour que la tâche `060062a0` soit appelée après la libération de SF.
Résultat : le rejeu ne bloque plus en régime fixe (`m` varie de 168 k à 305 k) mais il est très en retard — aucun
tick utile à la trame 1100. Toutes les variantes qui allongent SF font donc payer ~1 trame par trame au maître :
la tâche appelée côté deepeel n'est pas celle que Saturnus exécute à cet instant.

Le port SF lui-même est couvert par `saturn_pad` : une écriture de `$20100063` met SF à 1 (« SF port write
asserts busy »), ce qui fige le comportement matériel indépendamment des essais de latence.

#### Source d'interruption de la tâche SMPC (`0600629c`)

Sonde ajoutée à `DEEPEEL_SAT_PCHIT_FETCH_TRACE` : pour `0600629c`, elle imprime les trois dernières entrées
maîtres du journal d'IRQ (source, vecteur, niveau, horloge, PC interrompu, delta, phase). Résultat, trames 664-665 :

```
pcfetchtrace frame=664 pc=0600629c clock=303718626 pr=0600497c
pcirq back=0 src=0 vec=64 lvl=15 clock=303716112 ipc=06007204 dt=2514 phase=410194
pcirq back=1 src=20 vec=77 lvl=2 clock=303316436 ipc=060070a6 dt=402190
pcirq back=2 src=1 vec=65 lvl=14 clock=303308435 ipc=0600721a dt=410191
pcfetchtrace frame=665 pc=0600629c clock=304197286 pr=0600497c
pcirq back=0 src=0 vec=64 lvl=15 clock=304194774 ipc=06047e24 dt=2512 phase=410194
```

La tâche est donc appelée **2 514 cycles après l'IRQ VBlank** (`src=0`, vecteur 64, niveau 15, phase 407 680),
pas par l'IRQ SMPC (`src=7`) ni par le sprite end (`src=20`). L'IRQ `src=11` observée à la phase 416 426 arrive
après l'entrée de la tâche et ne la dispatche pas.

Comparaison : la référence écrit l'INTBACK à la phase **433 752**, deepeel vers **416 289** (entrée 410 194 +
boucle de délai). L'écart de ~23 500 cycles est dans le travail du gestionnaire VBlank avant la tâche, pas dans
la durée de SF. C'est ce décalage de tâche qui change l'instant où les wrappers interrogent SF, et donc le nombre
de trames perdues ; il reste à modéliser l'ordre des tâches du gestionnaire VBlank (ou le coût maître qui le
retarde), pas la latence SMPC.

#### Phase de l'IRQ VBlank : fin de la bordure basse (corrigé)

Sonde `REF_IRQTRACE` ajoutée localement à Saturnus : elle journalise chaque entrée d'interruption maître
(vecteur, timestamp, PC interrompu) et le front VBIN (`SCU_SetHBVB`). Sur le rejeu 3810M :

```
refvb   f=664 t=424071 sr=0100 pc=06047e2c
refirq  f=664 vec=64 t=424069 pc=06047e24      <- VBlank-IN accepté 2 cycles après le front
refsmpc f=664 cmd=10 phase=434120
```

Le front VBlank n'est donc **pas** à la fin de l'affichage actif (224 lignes = 407 680 cycles) mais à la
**fin de la bordure basse + 1 ligne** : en 320 points (ligne 1708) `233 * 1708 = 397 964`, en 352 points
(ligne 1820) `233 * 1820 = 424 060`, ce qui correspond aux `VTimings` de Saturnus (bordure basse finissant
ligne 232, modes 224/256 lignes ; 240 pour les modes 240 lignes). Deepeel levait l'IRQ VBlank à 407 680,
soit **9 lignes trop tôt**.

Correction dans `saturn_devices.c` : `vblank_line()` (233 pour VRES 0/2, 241 pour VRES 1/3) est utilisée pour
le front VBIN, le bit VB de TVSTAT, le tick CD et l'attente VBlank de l'INTBACK. Vérification sur le rejeu :

```
pcfetchtrace frame=664 pc=0600629c clock=303735006
pcirq back=0 src=0 vec=64 lvl=15 clock=303732492 dt=2514 phase=426574
```

- IRQ VBlank deepeel : phase **424 060** (référence 424 056/424 069) ;
- entrée de la tâche SMPC : phase 426 574 (2 514 cycles après l'IRQ), au lieu de 410 194 ;
- INTBACK écrit à la phase **432 669** (référence 433 752), au lieu de 416 289.

L'écart de phase de ~23 500 cycles demandé est donc expliqué et corrigé. Les marqueurs de sync ne bougent
pas encore (tick 907, copie 906-907) : la durée de SF par INTBACK reste ~0,17 trame contre ~0,90 dans la
référence. Mais l'instant d'émission est maintenant le bon, ce qui rend l'allongement de SF testable sans
décaler la tâche.

Mise à jour des fixtures `saturn_hblank` (VBlank à la ligne 233/241) et `saturn_scu_dma` (attente dans le
VBlank corrigé).

#### Séquence de commandes du chargeur et seconde remise à zéro du son

Après l'alignement du VBlank, la séquence SMPC du chargeur a été comparée commande par commande
(`DEEPEEL_SAT_SMPCDBG` contre `REF_SMPCLOG`), sous le modèle par défaut et avec SF allongé jusqu'à la phase
388 268.

Événements SNDON/SNDOFF (`0x06`/`0x07`), trame :

| | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| référence | 50/53 | 484/487 | 503/511 | 524/638 | 700/703 | **752/801** |
| deepeel défaut | 46/48 | 483/486 | 504/514 | 526/640 | 694/696 | **748/798** |
| deepeel SF allongé | 46/48 | 483/486 | 504/514 | 526/640 | 701/704 | **absent jusqu'à 1000** |

Le modèle par défaut suit exactement la séquence de la référence, avec 4 à 6 trames d'avance (le même retard
que le tick). Allonger SF aligne la **première** remise à zéro (700/703 contre 701/704) mais **retarde la seconde au-delà de
la fenêtre du TAS** : plus aucun SNDON/SNDOFF jusqu'à la trame 1000. Ce n'est pas une perte mais un décalage de
phase : aux trames 748-752 le modèle allongé exécute les boucles `060c2320`-`060c2360`/`060c7000` (copie vers la
WRAM haute) alors que le modèle par défaut est déjà à `0600dbb0` puis écrit SNDOFF.

Le SNDOFF de la seconde phase part de `060044ae` (wrapper `0600449a` : attendre SF clair, réécrire SF, écrire
`0x07`, attendre SF clair), à la phase 223 373 trame 748 dans le modèle par défaut. Sous SF allongé, ce wrapper
n'est pas encore atteint aux trames 748-752 : le chargeur est en retard d'une phase de copie, et chaque commande
INTBACK qui tient SF ~1 trame décale la suite d'autant. C'est l'explication des quatre échecs : la durée de SF
globale n'est pas le bon levier tant que l'ordre des tâches du chargeur n'est pas aligné.

État par défaut vérifié après ces essais : tick **907** (`clock=419801239`), copie **906-907**.

#### Phase de copie `060c2318` et arithmétique du retard SF

Sonde `DEEPEEL_SAT_PCHIT_FETCH_TRACE` sur `060c2320`/`060c7000` (modèle SF allongé, trames 748-752) :

```
pcfetchtrace frame=748 pc=060c2320 cpu=0 clock=343516072 pr=060c2404
pcfetchtrace frame=748 pc=060c2320 cpu=0 clock=343516140 pr=060c2408
...
```

Les appels viennent de `bsr 0x60c2318` répétés en séquence non déroulée depuis `060c23b0` à `060c2420`
(`bsr; add #1,r7`), et `060c7000` est la boucle de copie par blocs de 16 octets (`mov.l r1,@r11; add #4,r11;
... add #16,r4/r12/r13/r11`). Ce sont bien des routines de décompression/copie du chargeur, pas une tâche
SMPC.

Le décalage s'explique arithmétiquement : chaque INTBACK qui tient SF jusqu'à la phase 388 268 retarde d'une
trame toute tâche qui interroge SF pendant la fenêtre. Le SNDOFF par défaut part trame 748 (phase 223 373,
`pc=060044ae`) ; sous SF allongé il n'apparaît plus jusqu'à la trame 1000, soit **> 252 trames de retard
accumulées sur ~250 trames de charge**, c'est-à-dire ~1 trame perdue par trame. Ce n'est donc pas une tâche
perdue ni un bug de copie : c'est la conséquence directe de tenir SF pendant presque toute la trame alors que
l'ordonnanceur du jeu, lui, n'est pas modifié.

Piste mécanistique : dans Saturnus, `SMPC_Update` n'est appelé qu'aux accès/événements SMPC ; la commande
INTBACK écrite phase 433 752 n'est exécutée qu'au prochain accès SMPC du jeu, ce qui explique un SF relâché à
la phase 388 268 (et non à 17 700 comme ici). Modéliser ce service **sur accès SMPC** plutôt que sur un
échéancier par instruction est la prochaine correction à essayer ; elle alignerait la fenêtre SF sans ajouter
1 trame par trame.

#### Service SMPC sur accès/événement (`DEEPEEL_SAT_SMPCEVENT`)

Implémentation : `saturn_smpc_service()` publie la commande due, et n'est appelée qu'à un **accès SMPC**
(lecture/écriture) ou au **front VBlank** quand le mode événement est actif, au lieu de l'échéancier par
instruction. C'est le modèle de `SMPC_Update` de Saturnus.

Effet mesuré sur la fenêtre SF (trames 664-670) :

| modèle | SF relâché | durée busy |
|---|---|---|
| défaut | phase 17 700 (trame suivante) | ~0,13 trame |
| événement | phase **424 059** (front VBlank suivant) | ~0,98 trame |
| référence | phase **388 268** | ~0,90 trame |

La durée de SF est donc enfin du bon ordre (~1 trame). Mais le rejeu 3810M ne bouge pas :

```
wwatch frame=907 ... W4 060d2880 <- 060d28e0 clock=419801239
pcfetch frame=906 0601ef40=183 0600d4d0=2048 0601ef44=9058
pcfetch frame=907 0601ef40=76  0600d4d0=1152 0601ef44=5054
```

Tick **907**, copie **906-907**, identiques au défaut. Conclusion nette : **la divergence de durée SF n'est pas
la cause de l'avance de 5 trames** — la rendre fidèle ne déplace aucun marqueur. La différence restante est
ailleurs (cadence CD, ordre des tâches du chargeur ou coût maître), et l'écart de phase de la fin de commande
(424 059 contre 388 268) montre que l'accès SMPC qui la déclenche dans le jeu n'est pas encore au bon moment.

Le mode reste opt-in (`DEEPEEL_SAT_SMPCEVENT=1`) pour ne pas changer le comportement par défaut sans gain
démontré.

#### Cadence CD en cycles : corrigée, sans effet sur la sync

Les sondes `SECDELIV` journalisent maintenant l'horloge exacte (`clock=` côté deepeel, `t=` côté Saturnus).
Sur les livraisons consécutives (Δfad = 1) d'une lecture continue, trames 232-384 :

| | intervalles | médiane |
|---|---|---|
| deepeel | 179 680 constants, puis 191 4xx | 191 428 |
| référence | 179 161 / 208 616 alternés | **190 908** |

La médiane de la référence vaut exactement `28 636 360 / 150 = 190 909` cycles par secteur (double vitesse) :
Saturnus cadence le lecteur sur l'horloge CD (`DriveCounter += (44100*256)/150`). Deepeel dérivait l'intervalle
de la trame vidéo (`478 660 * 2/5 = 191 464`), soit **+0,29 % par secteur**. `sector_cycles()` utilise
désormais la constante CD `190 909`, et les fixtures `saturn_cd`/`saturn_mode2` ont été mises à jour.

Le rejeu 3810M ne bouge pas de trame :

```
wwatch frame=907 ... W4 060d2880 <- 060d28e0 clock=419712791
pcfetch frame=906 0601ef40=237 0600d4d0=2816 0601ef44=12232
pcfetch frame=907 0601ef40=22  0600d4d0=384  0601ef44=1880
```

Tick **907**, copie **906-907** ; seule l'horloge du tick recule de ~88 000 cycles. Deepeel était même
légèrement *plus lent* que la référence en livraison (152 trames contre 150 pour fad 0x96→0x18f), donc la
cadence CD n'est pas la cause de l'avance de 5 trames.

#### Phases des IRQ VDP1/VDP2 : alignées

Comparaison `DEEPEEL_SAT_IRQTRACE` / `REF_IRQTRACE` sur les trames 664-670 (maître) :

| source | avant | après | référence |
|---|---|---|---|
| `src=0` VBlank IN (vec 64) | 407 680 | **424 060** | 424 054-424 069 |
| `src=1` VBlank OUT (vec 65) | 0 | **14 560** | 14 525-14 569 |
| `src=20` sprite end (vec 77) | 8 000 | **16 381-16 384** | 16 225-16 297 |
| `src=75` (vec 75) | 432 806 | 432 803 | 433 827-434 289 |

Deux corrections :
- le **VBlank OUT** est levé à la fin de la bordure haute (ligne 8, phase ~14 560) au lieu du saut de trame
  (phase 0), comme `SCU_SetHBVB(!Out_VB)` de Saturnus ;
- la **fin de dessin VDP1** suit désormais un **parcours de liste au fil des cycles** (16 cycles par fetch +
  coût par commande : 12/ligne, 1/pixel), et l'**échange de buffers** a lieu au premier front horizontal après le
  VBlank OUT (ligne 9, phase 16 380), comme `vbcdpending` dans `vdp1.cpp`. L'IRQ `src=20` sort donc à
  16 381-16 384 (~90 cycles après la référence 16 225-16 297).

  L'ancienne constante de 16 250 cycles ajoutée au saut de trame était un **effet de bord** : sur le rejeu, la
  liste est vide (un `END`) au moment du `PTMR`, et la référence levait déjà le Draw End à l'échange ; les
  16 225 cycles mesurés étaient l'**acceptation** de l'IRQ après le gestionnaire de bordure, pas la durée du
  tracé. Les coûts par commande reproduisent l'oracle au cycle près (`15 580` et `3 648`).

Le rejeu 3810M ne bouge toujours pas :

```
wwatch frame=907 ... W4 060d2880 <- 060d28e0 clock=419712835
pcfetch frame=906 0601ef40=237 0600d4d0=2816 0601ef44=12228
pcfetch frame=907 0601ef40=22  0600d4d0=384  0601ef44=1884
```

Tick **907**, copie **906-907**. Les phases d'IRQ VDP1/VDP2 ne sont donc pas la cause de l'avance : elles sont
maintenant alignées à quelques dizaines de cycles près.

#### Travail CPU/jeu : l'avance naît entre les trames 640 et 694

Comparaison `DEEPEEL_SAT_ICOUNT` / `REF_ICOUNT` sur 655-710 : deepeel exécute **12,90 M** instructions maîtres
contre **15,14 M** pour la référence, soit **-2,24 M**. L'écart se creuse pendant la séquence du chargeur :
la paire SNDON/SNDOFF 524/638 est identique des deux côtés, puis la suivante tombe à 694/696 chez deepeel
contre 700/703 dans la référence — **6 trames d'avance acquises entre 640 et 694**.

Les séquences de commandes sont les mêmes (paires `0x19/0x1a` + INTBACK), mais deepeel les compresse : la
première partie du chargeur tient en ~54 trames au lieu de ~60. Avec SF allongé, cette première partie
s'aligne exactement (701/704 contre 700/703) mais la suite ne revient jamais : la remise à zéro de la trame 752
n'apparaît pas, même en limitant l'extension SF aux trames < 720 (aucun tick utile avant 932). L'extension SF
ne décale donc pas seulement le chargeur, elle change son chemin d'exécution.

Bilan : le temps périphérique mesurable est aligné (SF, CD, VBlank, sprite end, SMPC) ; l'avance restante de
5-6 trames est dans l'**ordonnancement des tâches du chargeur** entre 640 et 694, pas dans un coût matériel
isolé.

#### Fenêtre SF par défaut : tick 907 → 909, copie 908-909

La libération de SF mesurée dans Saturnus (phase **388 268**) est maintenant appliquée par défaut aux INTBACK :
le rapport est publié à l'échéance normale (le jeu reçoit ses données à temps), mais SF reste occupé jusqu'à la
phase mesurée. Une nouvelle commande annule l'échéance précédente, comme le ferait le jeu qui attend SF libre
avant d'écrire.

Effet sur la séquence du chargeur, désormais alignée sur la référence :

| SNDON/SNDOFF | référence | deepeel |
|---|---|---|
| paire 4 | 700/703 | **700/703** |
| paire 5 | 752/801 | **750/800** |

Marqueurs du rejeu 3810M :

| | avant | après | référence |
|---|---|---|---|
| tick utile | 907 | **909** | 912 |
| rafale de copie | 906-907 | **908-909** | 910-912 |

`clock=420666399` au tick 909. Les paires `0x19/0x1a` ne sont plus compressées. L'écart restant est de 3 trames
au tick et 2-3 à la copie, acquis après la trame 800 (la partie chargement est alignée).

Fixtures : `saturn_pad` attend maintenant que SF reste occupé jusqu'à la phase de libération mesurée, puis se
libère ; 25/25.

#### Après la trame 800 : où passent les 3 trames restantes

Comparaison 800-932 (défaut, tick 909) :

- **SNDON/SNDOFF** : deepeel 800, référence 801 — la séquence du chargeur est alignée à une trame près ;
- **instructions maîtres 800-909** : deepeel **29,84 M** contre **33,06 M** (-3,22 M). L'écart croît
  régulièrement : la référence exécute plus d'instructions, principalement dans les attentes matérielles ;
- aux trames 801-804, deepeel fait ~167-182 k instructions/trame contre ~258 k pour la référence. Les deux
  exécutent les mêmes boucles (`06068370` VDP2, `0606fd90`, `0606e600`), mais la référence y passe ~3x plus
  d'itérations.

La boucle chaude `06068370` lit un mot à **`0x25890008`**, soit `Results[2]/Results[3]` du bloc CD (pas CR1) :
elle attend que `Results[2]` passe à `0x01`. Comptage des lectures de ce mot par trame (poll PC `0606837x`) :

| trame | deepeel | référence |
|---|---|---|
| 801 | 533 | 688 |
| 802 | 549 | 721 |
| 803 | 533 | 718 |
| 804 | 507 | 672 |

Soit ~25 % d'attente en plus côté référence, insuffisant pour expliquer 3 trames. La sonde `DEEPEEL_SAT_CDRR`
journalise maintenant la phase de chaque lecture CD (`phase=`), ce qui permettra de comparer l'instant exact de
publication de `Results[2]` avec `REF_CDRR` (`t=`).

Conclusion de l'étape : le chargement est aligné, le tick a gagné 2 trames (909), et les 3 trames restantes ne
sont attribuables ni au SMPC, ni au CD (pacing et Results), ni aux IRQ VDP. Elles sont dans le volume
d'attentes CPU de la boucle de chargement/gameplay après 800.

#### Publication de `Results[2]` : alignée à ~1 000 cycles

Transitions de `v=0x100` lues à `0x25890008` (PC `0606837x`), phases par trame :

| trame | deepeel | référence |
|---|---|---|
| 802 | 2 514 / 8 606 / 14 698 / 20 790 | 1 401 / 6 053 / 10 705 / 15 357 |
| 803 | 1 333 / 5 322 / 11 430 / 17 538 | 2 185 / 6 845 / 11 505 / 16 165 |
| 804 | 70 / 6 310 / 12 050 / 18 290 | 225 / 2 861 / 7 561 / 12 221 |
| 805 | 1 126 / 7 366 / 13 606 / 19 846 | 497 / 3 861 / 8 565 / 13 269 |

Les instants de publication coïncident à ~1 000 cycles près. En revanche la **période du cycle de
scrutation** diffère : ~6 240 cycles chez deepeel contre ~4 660 dans la référence. C'est le coût de la boucle
de poll, pas un temps matériel : elle explique les 533-549 lectures/trame contre 672-721, mais pas un décalage
de progression, puisque la sortie d'attente est déclenchée par le changement matériel, pas par un nombre
d'itérations.

Les autres boucles chaudes de la fenêtre sont du code jeu, pas des attentes : `0606fd90` est une copie de
5 octets + un mot, `0606e600` un aiguillage d'état. Leur volume supérieur dans la référence reflète le
décalage de phase du jeu, pas un temps périphérique manquant.

Conclusion : `Results[2]`, dernière piste périphérique, est aligné. Les 3 trames restantes proviennent du
volume global de travail/ordonnancement du jeu, pas d'un temps matériel isolé.

#### Volume de travail 800-910 : pas de boucle dominante

Somme des huit PC les plus chauds par trame (histogrammes tronqués, donc indicatifs) sur 800-910 :

| PC | deepeel | référence | écart |
|---|---|---|---|
| 06007210 | 1 715 462 | 2 366 643 | +651 181 |
| 06007070 | 1 834 269 | 2 233 133 | +398 864 |
| 06007080 | 682 120 | 990 213 | +308 093 |
| 06006c9e0 | 432 118 | 566 743 | +134 625 |
| 06068370 (poll CD) | 35 868 | 161 012 | +125 144 |
| 06068380 | 24 260 | 143 521 | +119 261 |
| 0606fd80 | 0 | 36 425 | +36 425 |
| 0606e5a0 | 0 | 33 195 | +33 195 |

L'excédent de la référence est **réparti** sur le décodeur/copieur `06007xxx`, la copie `06006c9e0`/`0606fd80`
et la scrutation CD `06068370/380` ; aucune boucle n'explique à elle seule les 3 trames. Les PC `06007200/220`
sont quasi identiques (3,07 M contre 3,06 M), donc le nombre d'itérations du décodeur est le même : c'est le
temps par itération/attente qui diffère légèrement, accumulé sur ~110 trames.

Une tentative de dump **non tronqué** par PC (`DEEPEEL_SAT_HISTDUMP`/`REF_HISTDUMP`) a été faite puis retirée :
le vidage est déclenché par le premier CPU qui change de trame et ne capte donc qu'une partie des deux flux
(le dump de référence ne contenait que l'esclave). Il faut un accumulateur par CPU pour obtenir une
comparaison exacte ; c'est l'outil à construire avant de pouvoir corriger l'ordonnancement restant.

#### Histogrammes exacts par CPU (800-908 / 801-909)

Accumulateurs **par CPU** ajoutés (`DEEPEEL_SAT_HISTDUMP` côté deepeel, `REF_HISTDUMP` côté référence locale) :
deux tableaux 64 K séparés, accumulés chaque trame et vidés indépendamment du changement de trame (l'ancien
dump ne captait qu'un flux car les statiques du template `Step` sont propres à chaque CPU).

Fenêtres alignées sur l'événement SND (deepeel 800-908, référence 801-909), total maître :

- deepeel **29 591 138** instructions ;
- référence **32 858 200** (−3 267 062).

Le déficit est concentré dans le décodeur `06007xxx` : `06007230` +786 k, `06007210` +657 k, `06007080`
+594 k, `060070b0` +574 k, `06007070` +560 k. Or le **sommet de boucle** `06007200/220` est quasi identique
(3,09 M contre 3,04 M) : ce n'est pas un coût par itération, c'est un **nombre d'itérations différent**, donc
un décalage de progression dans la fenêtre. Aligner sur 109 trames ne suffit pas : il faut aligner sur une
frontière de **progression** (même bloc décompressé, même lecture CD), ce que les fenêtres par trame ne font
pas.

L'outil est maintenant en place ; la comparaison exacte exige des bornes de progression, pas de trame.

#### Une itération du décodeur : 92 cycles chez deepeel, 88 dans la référence

Trace de `06007200` (entrée de la boucle de décompression) avec l'horloge, trames 800-803, et distribution des
deltas entre deux entrées consécutives :

| | hits | médiane | mode | second mode |
|---|---|---|---|---|
| deepeel | 3 094 | **92** | 92 (1 922×) | 231 (77×) |
| référence | 3 370 | **88** | 88 (2 003×) | 217 (105×) |

Deepeel paie donc **4 cycles de plus par itération** (et +14 sur le second mode). C'est une divergence
d'instruction réelle, mais elle va dans le **mauvais sens** pour l'avance : à données égales, deepeel devrait
être plus lent. Corriger ce surcoût rendrait deepeel encore plus en avance : ce n'est pas la cause des 3 trames,
et il faudra le corriger *après* avoir trouvé la source de l'avance (sinon on l'aggrave).

La référence compense par davantage de travail dans la fenêtre (3 370 entrées contre 3 094 sur les mêmes
trames), ce qui confirme que la fenêtre par trame capture un décalage de progression, pas un coût.

Conclusion : l'avance résiduelle vient d'un **temps perdu par la référence ailleurs** (attente non modélisée),
pas d'un coût d'instruction deepeel trop faible. Le surcoût de 4 cycles/itération du décodeur est un bug de
fidélité à corriger séparément, une fois la source de l'avance identifiée.

#### L'attente manquante : la scrutation CD `06068378` (≈4× plus courte ici)

Trace de la boucle de scrutation CD (`06068378`, lecture de `Results[2]`), trames 801-803 :

| | hits | par trame | période médiane |
|---|---|---|---|
| deepeel | 2 088 | 694-704 | **29** cycles |
| référence | 8 145 | 2 597-2 776 | **28** cycles |

Le coût par itération est correct (29 contre 28, soit +1 comme le décodeur). La différence est le **nombre
d'itérations** : la référence scrute ~4× plus, soit ~76 k cycles/trame contre ~20 k, environ **56 k
cycles/trame d'attente en plus** dans cette boucle. C'est la première boucle où deepeel est globalement plus
rapide, et elle est dans le bon sens pour expliquer l'avance.

La condition attendue (masque dans `r3`, valeur `Results[2]/Results[3]` à `0x25890008`) est donc satisfaite
trop tôt chez deepeel : la commande CD concernée publie son résultat avant la référence. Les mesures
précédentes de phase de `Results[2]` regardaient la première transition par trame ; c'est la **durée avant
satisfaction** qui diffère.

C'est la piste chaude pour les 3 trames : aligner la latence de publication du résultat de la commande CD
scrutée (et non la cadence des secteurs ni `Results[2]` en général, déjà mesurés).

#### Le poll CD attend `HIRQ.CMOK` (r3=1), et sa latence n'est pas le levier

Sonde `polldbg` (masque `r3` au poll `0606837e`) + `DEEPEEL_SAT_CDCMD` / `REF_CDLOG` :

- `r3 = 00000001` des deux côtés : le jeu attend **CMOK** (commande CD terminée) dans `HIRQ` ;
- ~**156 commandes CD par trame** dans cette phase (comptage des écritures CR4) ; chaque commande est
  suivie d'une scrutation CMOK ;
- deepeel acquitte CMOK après `COMMAND_CYCLES = 64` cycles ; la référence facture les horloges CDB de la
  commande (60-300 unités selon l'opcode).

Essais de latence, tous sans déplacer le marqueur :

| `COMMAND_CYCLES` | tick | remarque |
|---|---|---|
| 64 (défaut) | **909** | référence 912 |
| 150 | 909 | inchangé |
| 420 | 909 | inchangé |
| 3 800 | > 1100 | charge bloquée (> 450 trames de retard) |

La différence de scrutation (~2 000 polls/trame, ~56 k cycles) ne se traduit donc pas en retard de jeu dans
cette plage : elle est vraisemblablement un **symptôme du décalage de progression** (la référence scrute plus
longtemps parce qu'elle est à un autre point de la séquence), pas la cause. Le défaut reste à 64 cycles ; la
sonde `DEEPEEL_SAT_CDCMD` est conservée pour la suite.

#### Chronologie de tâches 790-912 : pas de tâche sautée, la rafale de copie arrive 2 trames tôt

Échantillonnage du PC maître en fin de trame (`DEEPEEL_SAT_PCSAMPLE`) et au début de chaque trame côté
référence (`REF_PCFRAME`), trames 790-912. Les deux séquences parcourent les mêmes routines
(`06007xxx` décodeur, `0606c9e0`/`0606fd90`/`0606e600` copies et aiguillages, `060683xx` poll CD) ; aucune
tâche n'est absente d'un côté.

La seule divergence nette est la **rafale de copie** :

| | copie (PCHIT) | PC de fin de trame |
|---|---|---|
| deepeel | 908-909 | 909 : `0600d514`, 910 : `06044ec0` |
| référence | 910-912 | 909 : `060071d0`, 911 : `0601edc4` |

La copie lit les données CD et démarre 2 trames plus tôt ici. La chronologie de livraison mesurée
précédemment montre le même décalage cumulé (delta 0 à fad 0xb5, -8 à fad 0x12c6) : la rafale est en avance
parce que le jeu l'est déjà, pas parce qu'une tâche est sautée.

Conclusion : aucune tâche manquante à corriger dans la fenêtre ; l'avance résiduelle est en amont
(chargement/CD) et se propage jusqu'à la copie. Les leviers périphériques étant tous neutralisés, la suite
demande un alignement de progression plus fin (même secteur livré au même instant) ou l'acceptation que
l'écart de 2-3 trames est la somme de micro-différences de phase non attribuables isolément.

#### Alignement sur la progression CD : la copie est en aval, pas la cause

Mesures `SECDELIV` + `PCHIT 0601ef40` + commandes CD, fin de chargement :

| | dernier fad livré (b63) | début de copie | délai livraison→copie |
|---|---|---|---|
| deepeel | trame **897**, clock 415 221 983 | trame **908**, clock 420 198 951 | **10,4 trames** |
| référence | trame **899**, t=431 313 | trame **910**, t=324 456 | **10,8 trames** |

Le délai livraison→copie est quasi identique (0,4 trame d'écart) : la rafale de copie n'est pas déclenchée
plus tôt, elle hérite du décalage de livraison (2 trames).

La séquence de commandes CD (`0x51/0x52/0x53/0x61/0x62`, même PC `0606839e`/`060683a2`) le confirme : à la
trame 880, deepeel émet déjà `0x6100` (phase 74 440) et `0x6200` (phase 129 767) alors que la référence émet
`0x6200` en tout début de trame 880 puis `0x6100` seulement trame 882. **Deepeel a donc ~2 trames d'avance sur
le cycle de lecture CD dès la trame 880**, alors que l'écart n'était que d'une trame au marqueur SND 800/801.

L'avance est donc **cumulative** : ~1 trame gagnée entre 801 et 880, puis conservée jusqu'à la copie/tick. Ce
n'est ni une commande CD isolée, ni une tâche sautée, ni un temps périphérique mesurable : c'est la somme de
micro-différences de phase du cycle de chargement. L'attribuer demande une trace instruction par instruction
sur toute la séquence, pas une comparaison par fenêtre.

#### Appariement des commandes CD par argument : phases alignées (médiane 75 cycles)

Outil `tools/saturn_cdcmd_diff.py` : reconstruit les commandes CD depuis les quatre écritures CR1..CR4
(`DEEPEEL_SAT_CDCMD` / `REF_CDLOG`), les apparie par le **quadruplet d'arguments** (opcode, CR2, CR3, CR4)
avec la référence la plus proche dans une fenêtre de ±3 trames, puis compare les instants absolus
(`frame*478660 + phase`).

Résultat sur la fenêtre de chargement :

```
deepeel commands: 15351   reference commands: 21050
matched by (op,CR2,CR3,CR4) within 3 frames: 15299   unmatched deepeel: 52
delta (deepeel - reference) median 75 cycles, min -1184563, max 1429947
  op 0x00: n=9554 median=88
  op 0x51: n=4448 median=80
  op 0x61: n=218 median=-5229
  op 0x62: n=218 median=-7450
```

Les commandes CD sont donc émises **au même instant à ~75 cycles près** (les extrêmes sont des doublons
d'arguments apparus à plusieurs endroits du replay, pas un décalage). La conclusion précédente « cycle de
commandes CD ~2 trames en avance à la trame 880 » venait de l'appariement par index, qui mélangeait des
sélecteurs différents : elle est **infirmée**.

La boucle de commandes CD n'est donc pas la source de l'avance cumulative ; le temps perdu/ gagné est dans le
travail non-CD entre les commandes, et non dans l'émission ou la livraison CD.

#### Populations de commandes CD : la référence en émet 5 700 de plus

`tools/saturn_cdcmd_diff.py` rapporte maintenant les populations par opcode, pas seulement les instants :

| opcode | deepeel | référence | écart |
|---|---|---|---|
| `0x00` Get Status | 9 555 | 13 323 | **−3 768** |
| `0x51` Get Then Delete | 4 449 | 6 361 | **−1 912** |
| `0x61`/`0x62` | 224 | 229 | −5 |
| total | 15 351 | 21 050 | **−5 699** |

Le tampon CD est identique des deux côtés (200 blocs) et les sélecteurs de `0x51` sont les mêmes (3 quadruplets
uniques) : la différence n'est donc ni une taille de tampon ni un argument différent, c'est le **nombre de
lectures/scrutations** effectuées par la boucle du jeu. À ~700 cycles par commande (dispatch + attente CMOK),
1 912 lectures de plus représentent ≈ 1,3 M cycles, soit **~2,8 trames** — l'ordre de grandeur de l'écart
restant.

C'est une divergence **comportementale** de la boucle de chargement (la référence consomme plus de secteurs et
scrute plus souvent), pas une latence matérielle isolée. Le travail restant est de comparer les cibles/partitions
lues (ou l'état qui conditionne la boucle) pour expliquer pourquoi le jeu émet moins de commandes chez deepeel.

### État actuel et prochaines pistes

État vérifié du rejeu 3810M (modèle par défaut) :

| mesure | deepeel | référence |
|---|---|---|
| tick utile | **909** | 912 |
| rafale de copie | **908-909** | 910-912 |
| paires SNDON/SNDOFF | 700/703, 750/800 | 700/703, 752/801 |

Causes **mesurées puis écartées ou alignées** : durée SF (libération 388 268), cadence CD (190 909
cycles/secteur), latence CMOK (64/150/420 cycles), `Results[2]`, VBlank IN (424 060) / OUT (14 560), sprite
end (parcours de liste, 16 380), service SMPC, `HIRQ.CMOK`. La suite complète est verte (248/248).

Pistes restantes, par ordre de priorité :

1. **Travail CPU du chargeur entre les commandes CD** (la piste réelle) : le drive est fidèle (mêmes 15
   `Seek` avec les mêmes FAD, secteur livré 3-4 trames après le seek des deux côtés), mais le jeu émet les
   commandes 10-18 trames plus tôt ici à partir de la trame 609. Les 39 secteurs `0x4ddf`-`0x4e05` livrés en
   plus ne sont qu'une conséquence (Play arrivé 18 trames tôt, interrompu plus tard par le Seek suivant).
   Le temps est gagné dans le code du chargeur entre deux commandes, là où la référence exécute 5 699
   commandes de scrutation de plus. Instrumenter les intervalles entre commandes appariées (même PC/chemin
   des deux côtés), pas le drive ni le seek.
2. **Coût du décodeur** : une itération de `06007200` coûte 92 cycles ici contre 88 dans la référence (+4). Vrai
   bug de fidélité, mais il rend deepeel *plus lent* : le corriger aggraverait l'avance, donc à traiter après
   la piste 1, avec la même méthode (distribution des deltas par PC de la boucle).
3. **Trace instruction par instruction** bornée par la progression (même fad livré, même bloc décompressé) si
   1 et 2 ne suffisent pas ; l'appariement par trame est trompeur (décalage de phase).

Note : les nombres sur ROM réelle restent des observations de l'outil (RAM à zéro, registres événementiels
statiques), pas des mesures du matériel.

#### Livraison CD : le drive suit fidèlement, le jeu prend 10-18 trames d'avance

Mesure refaite **dans le même run de chaque émulateur** (trames 0-950 : `REF_CDLOG`/`REF_SECDELIV` contre
`DEEPEEL_SAT_CDCMD`/`DEEPEEL_SAT_SECDELIV`), après constat que la comparaison précédente venait de journaux
de runs différents :

| | deepeel | référence |
|---|---|---|
| secteurs livrés | 818 | 785 |
| FAD distincts | 806 | 767 (tous communs) |
| FAD livrés ici seulement | 39 (`0x4ddf`-`0x4e05`) | 0 |
| `Play` (0x06) | 302 | 255 |
| `Seek` (0x10) | 15 | 15 (mêmes FAD, mêmes arguments) |

Les 15 `Seek` portent **exactement les mêmes FAD des deux côtés**, et leur durée est fidèle : le secteur visé
arrive 3-4 trames après le `Seek` dans les deux émulateurs (ex. `12bb` : seek dp f=676 → première livraison
f=680 ; seek ref f=693 → f=696). Le modèle seek/délivrance n'est donc pas en cause.

Ce qui diverge, c'est **l'instant où le jeu émet les commandes** :

| Seek (FAD) | deepeel | référence | écart |
|---|---:|---:|---:|
| `0096` | 230 | 231 | −0,6 |
| `12c7` | 526 | 524 | +1,9 |
| `1372` | 609 | 619 | −9,9 |
| `0b16` | 633 | 644 | −11,7 |
| `0253` | 663 | 679 | −16,0 |
| `12bb` | 676 | 693 | −16,6 |
| `4ddf` | 688 | 706 | −18,0 |
| `1d8f` | 747 | 752 | −4,5 |
| `02ea` | 789 | 801 | −11,8 |
| `0263` | 806 | 818 | −12,1 |
| `0b2e` | 862 | 875 | −13,0 |

L'écart naît entre 526 et 663, se stabilise autour de 12-18 trames, et **le drive ne fait que suivre** : les
39 secteurs `0x4ddf`-`0x4e05` sont joués parce que le `Play` du jeu arrive 18 trames plus tôt et court jusqu'au
`Seek` suivant ; côté référence le même `Play` est interrompu presque aussitôt. Le `Play`/`Seek` `4ddf ff80`
n'est qu'à 1 trame d'écart (707 contre 708).

Conclusion : **aucun correctif de « lecture CD » n'est à appliquer au modèle matériel** — cadence, seeks et
routage des secteurs sont fidèles. Le temps gagné est dans le travail CPU du chargeur entre les commandes (le
même écart que les 5 699 scrutations de plus côté référence). Un réglage non matériel qui alignerait cette
chronologie irait dans la couche de compatibilité TAS (`DP_SAT_COMPAT=saturnus|ymir|yabause` +
`dp_saturn_replay_saturnus_seek`), jamais dans le défaut matériel.

---

## Partie B — autres rejeux (Clockwork Knight, Bomberman…)

### Clockwork Knight (USA, 3S), film 4236M

Le crash après la scène de Betsy a été corrigé dans m0boy. La
synchronisation du film reste en cours. Le film ezgames69v3 est
publié avec BizHawk 2.4.2 (50 667 trames, fiche TASVideos). Le
cœur original rejoué sous Wine sert désormais de référence pour
le parcours. Les essais antérieurs sont décrits dans
[MATERIEL.fr.md](MATERIEL.fr.md#clockwork-knight).

Plan de travail : reproduire le symptôme en capture DSY3, distinguer un
arrêt de l’hôte d’un blocage du jeu, puis remonter au premier écart causal.
Vérifier ensuite le passage au niveau avec le même film et conserver les
repères de comparaison dans ce journal.

### Reproduction du crash initial

- Le rejeu HLE saute 460 trames BIOS. Les captures locales sont dans
  `output/ck-sync/`. La référence de travail est
  `~/ck-align/saturnus-shift-4400.dsy` (Saturnus, masques décalés de
  240 trames). Les numéros de trame des deux captures ont des origines
  différentes.
- À vitesse CD normale, le rejeu headless s'arrête à la trame physique
  2770. À vitesse ×4, `terminal.dsy3` conserve l'état d'arrêt dans
  l'échantillon 1697. L'instruction `MOV.L @(4,R5),R6` à
  `$0600ECFA`, en slot de délai, lit l'adresse non alignée
  `$F9FB5853`. La pile d'exception contient `$0600ECF8` et le
  vecteur 9 mène au gestionnaire qui exécute `SLEEP` à `$060032EE`.
- À vitesse ×4, le domaine DSY3 `lram` (offset `$FA528`) passe de
  `$002F57E4` (échantillon 37) à `$F9FB584F` (321). La référence
  Saturnus initialise le même emplacement à `$002F57E4` à
  l'échantillon 752 et le conserve jusqu'à la fin de la capture.
  `DEEPEEL_SAT_WATCHW=002fa528:4` attribue les deux écritures au SH-2
  maître, PC `$06031EE4`, aux trames physiques 36 et 320. Les entrées
  voisines sont aussi réécrites. À vitesse normale, la même table
  contient d'autres valeurs invalides au moment de l'arrêt.
- Pour rejouer la sonde, définir `DEEPEEL_TASDB=$PWD/build/tasdb`,
  `DEEPEEL_SAT_CD_SPEED=4` et `DEEPEEL_SAT_WATCHW=002fa528:4`, puis
  lancer `build-lto/deepeel saturn explore CUE --tas BK2 --dsy
  output/ck-sync/watch.dsy3 --dsy-frames 2000 --dsy-no-image`.
  La vitesse ×4 sert à raccourcir l'essai. Le passage en jeu devra
  être vérifié à vitesse normale.
### Cause et correction

La deuxième copie par `$06031EBC` lit le port CD `$25818000` et
écrit 1876 octets à partir de `$002FA000`. La signature des octets
adjacents au pointeur permet de retrouver le secteur sur le disque :
FAD `$3CBC` (cinématique) au lieu de `$22FB` (table). Les deux
signatures commencent à l'offset brut `$52C` de leur secteur.

Le journal `cdlog` montre le triplet de commandes `48 11 48`
à l'arrêt de la cinématique. La pause (`11FF FFFF`) ne supprimait
que le temporisateur de fin. La livraison des secteurs de l'ancien
`Play Disc` restait programmée et repeuplait le sélecteur après son
vidage. Saturnus arrête cette livraison et demande un nouveau
`Play Disc` sur `$22D7`, dont le dernier secteur est `$22FB`.

Le correctif se trouve dans `m0boy/targets/saturn/runtime/saturn_cd.c`.
La commande Seek/Pause annule la lecture précédente et conserve les
secteurs déjà tamponnés jusqu'à leur suppression par le jeu.
Le test `saturn_cd` enchaîne la pause et le vidage du sélecteur. Il
contrôle le tampon après plusieurs périodes secteur, l'absence de
signal de fin de lecture et le FAD de la lecture suivante.

À vitesse normale, `desync timeline` à l'échantillon 673 montre
`E6 DA E5 09` avant correction et `00 2F 57 E4` après à l'offset
LRAM `$FA528`. Le nouveau rejeu réécrit la table correcte à la trame
physique 680. Dans la capture vidéo, le niveau « Betsy's Room »
est visible à l'échantillon 2800 et le personnage continue à avancer
jusqu'à 3500. Les images extraites de cette fenêtre sont réunies dans
`output/ck-sync/clockwork-normal.png`. La planche
`output/ck-sync/clockwork-avant.png` montre le fondu de la scène de
Betsy puis le noir jusqu'à l'arrêt du rejeu initial. Une seconde
capture sans vidéo avec le correctif final atteint 3000 trames.
Les sept premières commandes Play Disc après la cinématique ont les
mêmes arguments que chez Saturnus (journal
`output/ck-sync/play-disc-apres.txt`). Le rejeu complet de 50 667
trames reste à comparer pour mesurer la synchronisation à long terme.

```sh
deepeel desync timeline output/ck-sync/no-image.dsy3 /tmp/ck-fixed-1.dsy3 \
  --domain lram --range lram:0xfa528:0xfa52c --frame 673
deepeel desync image /tmp/ck-fixed-1.dsy3 2700-3500:100 '/tmp/ck-f1-%u.ppm'
```

Repères pour une prochaine session. Utiliser le journal CD pour
apparier les transitions plutôt qu'un décalage fixe lorsque les
lectures s'étalent sur des durées différentes. La capture DSY3
terminale permet de lire la pile du SH‑2 après un arrêt. Pour une
analyse au voisinage du VBlank, choisir `DEEPEEL_SAT_CAPTURE_LINE=254`
sur le rejeu m0boy. Cette option produit le même état DSY3 en chemin
rapide et avec la sonde de PC sur les dix premières trames vérifiées.
Les 16 tests Saturn de `build-lto` passent.

### Reprise après le passage en jeu

Un rejeu HLE à vitesse CD normale, sans image, atteint l'échantillon
6000. Capture locale dans `/dev/shm/ck-sync-6000.dsy3`, journal dans
`output/ck-sync/normal-6000.log`. Un premier essai sous `/tmp` a été
interrompu par le quota d'écriture. La référence Saturnus s'arrête à
4400 et limite la comparaison de cette session.

```sh
deepeel desync log /dev/shm/ck-sync-6000.dsy3 ~/ck-align/saturnus-shift-4400.dsy \
  --from-a 1643 --from-b 2344 --skip-op 00 --skip-op 50 --skip-op 51 \
  --ignore-word 4 --ignore-word 5 --ignore-word 6 --ignore-word 7 \
  --prefix --frame-alignment
```

Les 3779 commandes retenues ont les mêmes arguments et le même ordre de
l'échantillon m0boy 1643 / Saturnus 2344 jusqu'à 2748 / 3481. Sur les
1523 premières, le changement de cadence le plus marqué se situe entre
la pause et le vidage du sélecteur (1770 / 2472, écart de 702 trames)
et la sélection suivante, `4401` (2551 / 3284, écart de 733 trames),
qui précède la lecture du FAD `$064F`. Le FAD suivant `$072A` est
demandé à 2649 / 3382. Les réponses et les sondages de statut sont
exclus de cette comparaison. Pour localiser les 31 trames d'écart,
comparer VBlank, fin de dessin et lectures de manette dans la fenêtre
entre les deux commandes, en prenant la pause comme origine locale.
La suite du film reste à comparer avec une référence plus longue.

#### Localisation des 31 trames

La nouvelle capture est conservée sur le disque Windows dans
`/run/media/m/Windows/ck-sync/normal-2750.dsy3` (171 Mio, sans image,
vitesse CD normale). Elle s'arrête après la dernière commande utile
pour cette comparaison. `cd-comparison.txt`, `normal.frames` et
`reference.frames` dans le même dossier conservent le résultat de
`desync log` et les relevés DSY de PC, PR et interruptions.

| Repère DSY | m0boy | Saturnus |
| --- | ---: | ---: |
| Pause et vidage du sélecteur | 1770 | 2472 |
| Premier échantillon de la décompression avec PR `$00203382` | 1771 | 2472 |
| Passage au bloc suivant, PR `$00203398` | 1781 | 2497 |
| Activation de l'affichage, TVMD de `$0001` à `$8001` | 1792 | 2524 |
| Retour de la temporisation d'affichage, PR `$0601ED88` | 2545 | 3277 |
| Sélection CD `4401` | 2551 | 3284 |

De la pause à l'activation de l'affichage, il s'écoule 22 trames chez
m0boy et 52 chez Saturnus. Les deux captures ont ensuite 753 trames
entre l'activation et le retour de la temporisation. Elles comptent
chacune 753 interruptions sonores `$4B` pendant cette période, entre
les deux bornes (activation incluse, retour exclu).

Le SH-2 passe les trames supplémentaires dans le décompresseur
`$0601119C–$0601126C`. Les données compressées sont lues en LWRAM et
la copie de références arrière (`$06011226–$06011236`) relit puis
écrit des octets dans la VRAM du VDP2 via la fenêtre non cachée
`$25E00000`. Lors de la réactivation de TVMD, les 158 720 octets du
domaine `vram` entre les offsets `$00000` et `$26C00` exclu sont
identiques. Le reste du domaine présente des écarts. La décompression
explique où le délai apparaît. Le coût exact des accès LWRAM et
VDP2 reste à isoler. À vérifier en priorité, les lectures et
écritures VRAM du SH-2 au niveau du bus B, puis le débit de cette
boucle avant de rejouer le film complet.

### Débit CD en jeu libre

`DEEPEEL_SAT_DRIVE_FAST=1` active le mode de diagnostic déjà présent
dans m0boy. La recherche d'une lecture Play Disc est supprimée, les
secteurs arrivent en rafale jusqu'à remplir le tampon de 200 secteurs
et la pause de fin de lecture est immédiate. Les horloges du jeu et
les autres temporisateurs CD restent actifs. `DEEPEEL_SAT_CD_SPEED`
règle seulement le cadenceur des secteurs, de 1 à 16, avec la
recherche conservée.

Sur 240 trames de démarrage HLE sans film ni entrée, la lecture de
37 secteurs à `$22D7` prend 22 trames physiques en mode normal et
se termine dans sa trame de lancement en mode rapide (53 contre 12).
La lecture de 237 secteurs à `$394C` prend 103 trames en mode normal
et 5 en rapide, avec 200 secteurs encore dans le tampon à la fin de
la livraison rapide. Le jeu doit donc toujours consommer des secteurs
pour libérer des places. Sa boucle d'attente matérielle peut sortir
plus tôt, tandis qu'une attente sur le VBlank ou une cadence de
cinématique peut continuer à imposer son propre délai. Cet essai
s'arrête au début de la cinématique. Le mode rapide reste un réglage
de diagnostic hors synchronisation TAS.

### Latence des lectures CD autour de Betsy

Relevé réalisé à partir des deux captures existantes, à partir de m0boy 1643
et Saturnus 2344. `desync log --saturn-cd` affiche le FAD et le LBA demandés,
le compte de secteurs, les demandes au tampon et le bit de réponse DTREQ.

| FAD initial | Secteurs | Play Disc m0boy / Saturnus | Premier transfert après Play | Dernier transfert après Play m0boy / Saturnus |
| --- | ---: | --- | --- | --- |
| `$0025C9` | 302 | 1643 / 2344 | +7 / +7 | +127 / +128 |
| `$00064F` | 219 | 2551 / 3284 | +9 / +9 | +96 / +96 |
| `$00072A` | 230 | 2649 / 3382 | +7 / +7 | +99 / +99 |

Les 751 commandes `Get Sector Data` acceptées demandent chacune un secteur
à l’offset 0 du sélecteur 0. Le FAD courant renvoyé par le lecteur suit la
même suite dans les deux captures. Une fois chaque `Play Disc` aligné,
495 transferts tombent dans la même trame relative et 256 une trame plus
tard dans Saturnus. Entre le premier et le dernier transfert, la cadence
observée est d’environ 2,5 secteurs par trame. La cadence CD observée
n’explique donc pas les 30 trames prises par la décompression.

Les deux journaux omettent les sondages `$51` dans ces captures. Le
premier DTREQ indique que le secteur est disponible au plus tard dans
cette trame, et le FAD de la réponse est la position courante du lecteur.
Le prochain relevé CD, si une divergence le justifie, peut activer
`DEEPEEL_SAT_CDLOG_SECTOR_COUNT=1` des deux côtés pour observer le tampon
aux sondages du jeu, en surveillant les pertes du journal. Un horodatage
exact du remplissage du tampon demanderait un événement émis au moment
de l’insertion. Relevé décodé sur le disque Windows dans
`/run/media/m/Windows/ck-sync/cd-timing.txt`.

```sh
w=/run/media/m/Windows/ck-sync
deepeel desync log "$w/normal-2750.dsy3" "$HOME/ck-align/saturnus-shift-4400.dsy" \
  --saturn-cd --from-a 1643 --from-b 2344 \
  --only-op 10 --only-op 11 --only-op 61 --list 757 > "$w/cd-timing.txt"
```

### Cycles de la boucle SH-2 de décompression

Deux sondes d’écriture sur la plage VRAM physique `$05E23000–$05E2307F`
ont capturé les mêmes 128 valeurs aux mêmes adresses (m0boy 1779,
Saturnus 2494 en trames du pilote à partir de zéro). Le rejeu suit le
film 4236M résolu par TASVideos avec vitesse CD normale et garde le
décalage de 240 masques de la référence. Les sondes
`DEEPEEL_SAT_WATCHW=05e23000:80` et
`BIZHAWK_SAT_WATCH_WRITE=05e23000:80` consignent respectivement
l’horloge maître de m0boy et l’horloge de bus dans la trame Saturnus.
Les dumps DSY ont été dirigés vers `/dev/null`.

Le PC rapporté pour l’écriture en slot de délai `$06011236` est
`$06011234` chez m0boy et `$06011228` ou `$0601123A` côté Saturnus,
selon l’issue du branchement. Le littéral `$0601124E` est rapporté
comme `$06011252` en PC de pipeline Saturnus. Après normalisation,
`desync trace-cmp` aligne 128 écritures (120 copies et 8 littéraux).
`--cycle-deltas` signale l’écart dès `$05E23000→$05E23001`,
**9 cycles m0boy contre 52 Saturnus**. Sur les 73 passages entre
deux octets du même token de copie, Saturnus donne 52 cycles si la
seconde branche est prise (27 cas) et 51 si elle termine le token
(46 cas). m0boy donne 9 dans les deux cas. Entre la première et la
dernière écriture de cette fenêtre, les horloges avancent de
3 646 et 9 794 cycles.

La sonde isolée m0boy a rejoué les octets du programme autour de
`$06011226`. Les sept instructions `$06011226–$06011232` coûtent
une unité chacune, lecture HWRAM du curseur, écriture HWRAM du
curseur et lecture VRAM `MOV.B @R0+,R1` comprises. La paire
`BT/S` et `MOV.B R1,@R2` coûte deux unités, branche prise ou non.
Les deux relevés m0boy utilisent l’interpréteur (`SATURN_NATIVE_HEADER`
vide).

Dans le code de l’oracle Saturnus, `SCU_FromSH2_BusRW_DB` découpe
même la lecture d’un octet en deux lectures B-bus de 16 bits.
`BBusRW_DB` avance l’horloge de 20 cycles pour chacune, soit 40
cycles de bus pour la lecture `$06011230`. L’écriture de l’octet
`$06011236` avance l’horloge de bus de deux cycles et réserve trois
cycles de plus avant le prochain accès B-bus. Le modèle tient aussi
compte du pipeline, du cache et du SDRAM côté HWRAM. Le relevé
entre écritures mesure l’itération entière. Les coûts CPU séparés
côté Saturnus restent à instrumenter pour distinguer ce qui se
recouvre dans le pipeline. Les valeurs sont celles des émulateurs.

Les traces et la normalisation sont sur le disque Windows dans
`/run/media/m/Windows/ck-sync/` (`cycle-{m0boy,saturnus}.log`,
`cycle-align.py`, `cycle-intervals.txt` et `cycle-*.trace`). La
comparaison horodatée se reproduit ainsi.

```sh
w=/run/media/m/Windows/ck-sync
deepeel desync trace-cmp "$w/cycle-m0boy.trace" "$w/cycle-saturnus.trace" \
  --names m0boy,Saturnus --cycle-deltas
```

#### Timing des accès VRAM et comparaison des modèles

- Sega, [SCU Final Specs, précaution 32](https://antime.kapsi.fi/sega/files/ST-210-110194.pdf#page=13). Une lecture SH-2 de 8 ou 16 bits sur le bus A ou B déclenche une transaction externe de 32 bits. Une écriture conserve sa largeur. Sega indique que les lectures d’octets consécutifs prennent donc plus de temps que les écritures.
- Sega, [manuel VDP1, p. 19](https://antime.kapsi.fi/sega/files/ST-013-R3-061694.pdf) et [manuel VDP2, § 3.3, p. 35](https://antime.kapsi.fi/sega/files/ST-058-R2-060194.pdf). Pour VDP1, les accès passent par un arbitrage qui peut entraîner plus de dix cycles d’attente. Pour VDP2, en période d’affichage, la VRAM accorde les accès CPU selon le créneau de la banque et une lecture suspend le CPU jusqu’à sa disponibilité. Ces documents établissent la dissymétrie et les attentes variables. Ils ne donnent pas une latence CPU fixe valable pour la boucle de Clockwork Knight.
- Saturnus, `scu.inc::BBusRW_DB` et `SCU_FromSH2_BusRW_DB`. Les deux phases de lecture de 16 bits coûtent 14 cycles chacune sur VDP1 et 20 chacune sur VDP2. Une écriture CPU avance le bus de 2 cycles et réserve 9 cycles supplémentaires côté VDP1, 3 côté VDP2, avant le prochain accès B-bus. La réservation et la progression CPU se recouvrent.
- [Ymir, `Saturn::ConfigureAccessCycles`, révision 0159aa2](https://github.com/StrikerX3/Ymir/blob/0159aa2/libs/ymir-core/src/ymir/sys/saturn.cpp). La table active modélise 22/2 cycles lecture/écriture en VRAM VDP1 et 20/2 en VDP2. La table commentée qui passe `misctest` affiche 45/45 et 40/40. Le code justifie la table active par les approximations de son cache, de son tampon d'écriture et du contrôleur de bus SH-2. Le pilote headless local a démarré Clockwork Knight et journalisé 2800 trames sans entrées. Ce parcours n'a pas atteint la séquence CD post-Betsy du film et ne donne aucun relevé de cycles comparable sur cette scène.
- Yabause, source locale BizHawk 1.11.4, `sh2int.c::SH2movbl/SH2movbs`, `memory.c::MappedMemoryReadByte`, `vdp2.c::Vdp2RamReadByte`. Les instructions facturent un cycle et l'accès VRAM appelle directement la mémoire, sans latence supplémentaire. Ce modèle est proche de m0boy sur cet accès. Le hook Yabause de desync journalise les accès et leur trame, sans horloge par accès. La comparaison Yabause ici est une lecture du code.

Le premier bloc, PR `$00203382`, se décompresse en VDP2. En
inspectant les registres de la DSY3, les blocs suivants (PR
`$00203398`, `$002033A0`, `$002033A8`, `$002033B0`) utilisent
la VRAM **VDP1**. Le bloc `$00203398` a par exemple ses pointeurs
de lecture et d’écriture vers `$25C1AF60` au début du bloc côté
m0boy, et vers `$25C1B8E2` et `$25C1BC3B` pendant la première
trame du bloc côté Saturnus. Le coût de la copie VDP2 ne peut donc
pas expliquer à lui seul la durée jusqu'à TVMD.

L'essai de compatibilité VDP2 ajoute 40 cycles sur les lectures CPU
de VRAM et 2 sur les écritures. Sur les 128 écritures VDP2 alignées,
les 73 itérations consécutives du même token passent toutes de 9 à
51 cycles. Les mêmes intervalles chez Saturnus coûtent 51 ou 52
cycles. Sur la fenêtre complète, l'essai passe de 3646 à 8660 cycles,
contre 9794. La réactivation TVMD passe de 1792 à 1805, et les
158720 octets du bloc VDP2 concordent encore au moment de la
réactivation. La VRAM hors de ce bloc comporte aussi d'autres
données, qui diffèrent dans la capture.

Les tables de latences des émulateurs servent à la compatibilité du
film. Le modèle matériel de m0boy devra reproduire les phases et
l'arbitrage du bus. Aucun coefficient fixe issu de ces essais ne
constitue une mesure sur console. Pour la reprise, utiliser les fichiers
`saturnus-waits.*`, `trial.regs`, `ref.regs` et `ymir-clockwork-idle.log`
sous `/run/media/m/Windows/ck-sync/`. Les quatre manuels Sega y sont
également conservés en PDF et en texte.

#### État vérifié avant reprise

Le coût de `BT/S` et `BF/S` pris est corrigé directement dans
m0boy. La branche consomme deux états au lieu d'un, auxquels
s'ajoute l'instruction exécutée dans le slot. Le test `saturn_native`
vérifie 3 cycles pris, 2 cycles sans branchement, avec le même
résultat pour le slot natif et interprété.
[Manuel Hitachi SH‑1/SH‑2, tableau 5.7](https://bitsavers.trailing-edge.com/components/hitachi/superH/1995_SH1_SH2_Programming_Manual_3rd_Edition.pdf#page=40)

La compatibilité de relecture est une **option de construction valuée**,
désactivée par défaut : `-DDP_SAT_COMPAT=none|saturnus|ymir|yabause`
(`DP_SATURNUS_TAS_COMPAT=ON` reste accepté comme alias de `saturnus`).
Le défaut `none` garde les timings matériels du core SH-2 (table
instruction par instruction de `docs/platform/saturn/cpu/SH2.md`). Chaque valeur sélectionne
les coûts par opération de l'émulateur qui a enregistré le film ; `saturnus`
applique en plus `cmake/m0boy-saturnus-tas-compat.patch` sur une copie du
runtime dans le répertoire de build. Les incréments Saturnus sont 28/6 cycles
en lecture/écriture VRAM VDP1 et 40/2 en VDP2, pour les accès CPU. Les six
cycles VDP1 en écriture approchent le coût combiné observé dans le rejeu,
dont une partie dépend du tampon d'écriture dans Saturnus.

| Variante | Pause | TVMD | Durée |
| --- | ---: | ---: | ---: |
| m0boy initial | 1770 | 1792 | 22 |
| Essai VDP2 seul | 1770 | 1805 | 35 |
| Essai VDP1 et VDP2, avant correction du branchement | 1770 | 1821 | 51 |
| Correction SH‑2 et patch Saturnus | 1770 | 1822 | **52** |
| Saturnus | 2472 | 2524 | **52** |

Avec la dernière variante, la scène reste affichée pendant les
mêmes 753 trames entre TVMD et PR `$0601ED88`. Les 158720 octets du
bloc VDP2 concordent. Les 625 transactions CD consécutives comparables
jusqu'à la fin de la capture (m0boy 2640) présentent un décalage
de 702 à 703 trames, contre 701 à 702 avant cette scène. La sonde
VDP1 aligne 128 écritures par PC, adresse et valeur. Le modèle
compatibilité dépense 6315 cycles sur cette fenêtre, contre 6600
chez Saturnus. La concordance à la trame près sur cette scène
laisse des écarts entre instructions et un décalage absolu hérité
du démarrage.

La capture finale `saturnus-final.dsy3` et les relevés
`saturnus-final.{frames,log,trace}` et `saturnus-final-after.cd`
sont dans `/run/media/m/Windows/ck-sync/`. Les mesures du dernier
rejeu s'arrêtent à la trame 2640. À la reprise, utiliser les premiers
écarts CD et les entrées TAS avant Betsy pour réduire l'écart de
phase restant, et mesurer les attentes B-bus sur une console pour
le modèle matériel.

### Reprise après le signalement d’un nouveau gel

Le rejeu 4236M en HLE, à vitesse CD normale, avec le correctif SH‑2
et le patch Saturnus, atteint 12 000 trames avec un code de sortie
nul. Le journal et la capture sans images sont
`post-betsy-12000.{log,dsy3}` sur le disque Windows. Le premier
diagnostic s'arrêtait avant la fin des chargements du niveau. Le
nouveau rejeu compare 3779 commandes CD successives à l'ancienne
référence Saturnus, jusqu'aux trames 2779 et 3481 respectivement.

Le SH‑2 maître exécute la logique du niveau avant la trame 4549.
De 4549 à 6983, les échantillons tombent sur la boucle
`$0600302A–$0600302E`, qui attend que le mot à `$06036204`
devienne non nul. VBlank et les interruptions continuent. Ce mot
vaut 1 à 4548, 0 à 4600, puis 1 à 6984. La reprise du code du
niveau à 6984 coïncide exactement avec la seconde impulsion Start,
après celle de 4549. Avec les 460 trames sautées par le HLE, ces
deux impulsions sont aux trames 5009 et 7444 du BK2. Le rejeu
fait donc apparaître une pause réversible, distincte de l'exception
d'adresse du premier diagnostic. Il reste à déterminer pourquoi
le film envoie Start à ce moment dans le rejeu de publication.

#### Start sur l'écran « Betsy's Room »

Le déclencheur signalé est un appui manuel sur Start sur la scène.
Pour l'isoler, `betsy-start1850.pad` reprend les entrées de démarrage,
puis envoie Start seul aux trames de capture 1850–1853 et relâche
la manette. Les deux essais utilisent ce même fichier via
`saturn explore --dsy-window --dsy-pad`, sans lancer le BK2 complet.

- L'ancien `build/deepeel` rend dans une fenêtre Vulkan et s'arrête
  à la trame physique 2770 (échantillon DSY3 2767). Le gestionnaire
  termine sur `SLEEP` à `$060032EE`, le PC empilé vaut `$0600ECF8`
  et le pointeur LWRAM `$002FA528` vaut `$E6DAE509`. Ce sont les
  signatures de l'ancienne corruption CD. Le processus retourne 1
  après avoir écrit sa capture terminale `betsy-window1850.dsy3`.
- Le binaire de contrôle `deepeel-betsy-current`, relié au runtime CD
  corrigé et au SH‑2 actuel, atteint la trame de capture 3150 avec
  code de sortie nul en fenêtre Vulkan. L'option de timing TAS est
  désactivée. Le pointeur est `$002F57E4`. L'image
  `betsy-current-window.png` montre le chevalier, les objets et le
  HUD. À ce point, la DSY3 contient 22 506 mots non nuls dans
  `vdp1display` et 22 511 dans `vdp1draw`.

Le binaire CMake complet `build-betsy/deepeel` sur le disque Windows
répète le même parcours en Vulkan jusqu'à 3150. L'image finale
`betsy-cmake-window.png` est identique à celle du binaire de contrôle.
Le pointeur et les comptages VDP1 concordent dans
`betsy-cmake-window.dsy3`. Les tests `saturn_cd` et `saturn_native`
passent dans ce build.

Dans `betsy-old-vs-current.cd`, la première divergence de commandes
dans la fenêtre ouverte à 666 est à 673/674. Juste avant, la lecture
`61` trouve la tête du lecteur à `$3ED0` du côté qui crashe et à
`$22EA` avec le correctif. La première lecture comparée suivante
atteint `$22EB` côté corrigé. Les commandes de chargement ultérieures
peuvent rester identiques malgré la corruption plus tôt dans le film.

Les nouveaux domaines facultatifs suivent les rôles affichage et
dessin, ce qui permet de distinguer un tampon vide d'un problème de
composition VDP2. Les artefacts de reproduction restent sous
`/run/media/m/Windows/ck-sync/`.

### Comparaison du parcours 4236M après Betsy

La base TASVideos associe la piste 1 au jeu 2052, version 2165, et
le film 4236M à BizHawk 2.4.2. Le BK2 reste intact. Le rejeu local
Saturnus utilise toujours le cœur récent, le BIOS US 1.00a et un
délai fixe de 240 trames sur les deux manettes. Les numéros DSY
rapportés au film valent donc Saturnus moins 240 et HLE plus 460.

La nouvelle capture Saturnus reproduit la pause à sa trame 5249,
soit la trame 5009 du film. Le mot à `$06036204` passe à zéro au
même numéro de trame du film dans les deux noyaux. Dans Saturnus,
l'image situe la pause devant la plateforme suspendue et le bloc K,
dans Betsy's Room. Le BK2 envoie 1 480 trames d'entrées non neutres
entre les deux pressions Start. La pause des deux rejeux locaux
ne suffit donc pas à valider le parcours du film de publication.

La comparaison `desync log` retrouve le même préfixe de 3 779
commandes CD filtrées, jusqu'à la trame 2779 HLE et 3481 Saturnus.
Le décalage entre les deux varie de 701 à 703 trames autour des
chargements. En jeu, un alignement des listes VDP1 sur les numéros
du film (+700 entre captures) retrouve notamment 80 blocs de
commandes identiques sur 200 entre les trames HLE 3300 et 3499
sur la fenêtre VRAM `$20–$FF`. Une liste différente à la même
trame peut être en cours de construction par le SH‑2. Les listes
et les images servent à chercher deux états de jeu durablement
distincts avant de remonter aux entrées et à leur échantillonnage.

La [vidéo de publication](https://tasvideos.org/4236M) montre
le premier niveau terminé vers 75 secondes. Les rejeux à vitesse
normale restent dans la première salle à ce repère. Le premier
écart qui change la route est l'appui Start de la trame BK2 728.
L'octet de manette `OREG2` (`$20100025`) vaut `$F7` aux trames
DSY 268 HLE et 968 Saturnus. Le bit Start actif bas a donc été
présenté par le SMPC. Le jeu ne suspend la lecture de la cinématique
qu'à l'appui suivant, à la trame BK2 1053, dans les deux rejeux.
La vidéo publiée montre une extinction de la première cinématique
vers 14,4 secondes, après le carton de l'encodage.

| Événement CD | HLE normal | Saturnus récent | HLE ×2 | HLE ×4 |
| --- | ---: | ---: | ---: | ---: |
| Play Disc, FAD `$3A3D` | 185 | 883 | 127 | 97 |
| Pause Disc de la cinématique | 593 | 1293 | 268 | 268 |
| Play Disc, FAD `$064F` du premier niveau | 2582 | 3284 | 1615 | 1615 |
| Premier Play Disc après la fin du niveau | absent jusqu'à 12000 | absent jusqu'à 8740 | 4239 | 4239 |

Les deux accélérations conservent les recherches CD et rejouent
les entrées originales, sans décalage d'entrée ajouté. L'avance
prise avant le premier appui Start permet de quitter la cinématique
à la trame du film 728. En ×4, le rejeu atteint le deuxième niveau
et reste en jeu à la trame HLE 5200. Les images du premier niveau
suivent le parcours publié avec des différences visuelles. Les
relevés `film4236-play*.txt`, les captures DSY3 et les planches
`film4236-*-startup.png` et `film4236-cd4-route.png` sont conservés
sur le disque Windows. Les multiplicateurs mesurent la sensibilité
du film aux temps de livraison. Les durées de lecture des secteurs
du tag 2.4.2 sont calculées sur 150 secteurs/s dans la piste de
données. La différence de timing exacte reste à isoler avec ce
cœur et le BIOS US 1.00 du film.

Le rejeu ×2 terminé sur 9 000 trames suit aussi le premier niveau.
Les essais ×2 et ×4 ont la même suite de 46 commandes Play Disc et
Seek/Pause jusqu'au chargement de 1‑2. Les données de cette salle
terminent leur chargement à 4783 en ×2 et 4734 en ×4. Dans l'essai ×2,
le joueur revient au début de la deuxième salle avant la trame du
film 7444, où Start le laisse en pause. La vidéo publiée passe
par la sortie secrète de 1‑2 puis avance jusqu'au boss. Le réglage
×2 résout donc le premier écart de route et laisse une divergence
dans 1‑2. La planche est `film4236-cd2-route.png`. L'essai long ×2
`film4236-native-cd2-full.dsy3` a été interrompu sur demande avec
une capture partielle. Utiliser la capture terminée
`film4236-native-cd2-9000.dsy3` pour reprendre.

La distribution BizHawk 2.4.2 est extraite sous
`/run/media/m/Windows/ck-sync/BizHawk-2.4.2/`. Comparer d'abord la
sortie de la cinématique à 728 et l'entrée de 1‑2 avec ce cœur.
Le BIOS US 1.00 SHA‑1 `faa8ea183a6d7bbe5d4e03bb1332519800d3fbc3`
n'a pas été retrouvé localement. Un essai avec le BIOS US 1.00a
disponible peut isoler les différences entre révisions de Saturnus.

### Référence BizHawk 2.4.2 sous Wine

Le fichier `ss.wbx.gz` de la distribution 2.4.2 tourne sous
Wine avec .NET 8. Le lanceur de diagnostic `sat242.cs` lit les
deux manettes et les commandes de console directement dans
`Input Log.txt`, à partir de la première trame et avec les réglages
Saturnus par défaut de cette version. L'API TASVideos confirme le
choix de la version. L'essai emploie le BIOS US 1.00a disponible.
Le noyau natif est celui de la distribution. Le lanceur réutilise
`BizHawk.BizInvoke` du tag 2.4.2 recompilé avec
`AssemblyBuilder.DefineDynamicAssembly` et un `callvirt` pour
le callback d'interface. Mono natif s'arrête sur le constructeur
Unix de Waterbox, Wine Mono sur le proxy `SetFirmwareCallbacks`.
Les sources de l'adaptation .NET, la DLL d'origine et le lanceur
sont sous `/run/media/m/Windows/ck-sync/`. Ce préfixe Wine
doit présenter Windows 10 à l'hôte `dotnet.exe` du répertoire
`dotnet-win`. Le réglage temporaire utilisé pour cet essai a
été retiré après l'arrêt des captures.

Le rejeu 2.4.2 sans décalage se termine à la borne choisie de
8 500 trames. La cinématique s'arrête au Start de 728, puis le
rejeu traverse 1‑1 et trouve la sortie secrète de 1‑2. Les Start
5009 et 7444 arrivent pendant les cinématiques de transition.
Les planches `film4236-242/opening.jpg` et
`film4236-242/route.jpg` montrent ces repères. La référence
récente avec le décalage de 240 trames ne convient plus pour
valider le parcours du film.

La seconde exécution instrumentée de 2.4.2 intercepte son
callback de lecture disque. `film4236-242-full/sectors-0.dsy3`
contient les LBA en ordre d'appel, trame du film par trame du film,
dans le domaine `cdread` (entiers 32 bits signés little-endian).
`show-sat242-sectors.py` produit `sector-runs.txt`. Le callback
sert aussi à lire le sous-code et peut demander plusieurs fois
le même LBA pendant une pause. Il ne date pas la remise du secteur
au SH-2. L'enregistrement de référence a été arrêté après 11 500
trames pour lancer les essais natifs en séquence.

| Premier accès au FAD | BizHawk 2.4.2, trame du film | HLE normal, trame du film | HLE, recherche 2.4.2 et 150 secteurs/s |
| --- | ---: | ---: | ---: |
| `$394C`, données de la première cinématique | 523 | commande à 519 | secteur à 503 |
| `$3A3D`, flux de la cinématique | 637 | commande à 645 | secteur à 615 |
| `$22D7`, retour au titre | 782 | commande à 1121 | secteur à 792 |
| `$2523`, transition vers Betsy | 1652 | commande à 2035 | commande à 2035 |

Le `cdb.cpp` de 2.4.2 modélise la recherche avec 256 000 unités
d'horloge, puis deux périodes de secteur et un terme de distance.
La fonction `seek_time` de m0boy utilisée ici part de treize
périodes et ajoute des termes de direction et de distance.
L'essai natif `film4236-native-oldseek-9000.dsy3` (interrompu
après l'entrée dans le niveau) remplace seulement ce calcul dans
un binaire de travail. Le lecteur garde le débit normal. Start
728 arrête la première cinématique. Le retour au titre et
l'appui 1053 divergent encore, puis Betsy commence au même
repère tardif qu'en HLE normal. Avancer toutes les entrées de 24
trames avec ce calcul remet le flux initial autour de 639 mais
fait de nouveau manquer Start 728
(`film4236-native-oldseek-shift24-1300.dsy3`).

En 1‑2, la référence commence à lire `$0810` à 5129 et `$08EB`
à 5217, puis atteint `$0A02` à 5334. Le ×2 HLE termine ces blocs
à la trame du film 5243. La fin de lecture arrive environ 90
trames plus tôt.

L'essai `film4236-native-oldseek-from4200-7700.dsy3` conserve le
début en ×2 et reprend les recherches 2.4.2 avec 150 secteurs/s à
la trame physique 4200, avant la transition 1‑1 → 1‑2. Le script
`film4236-cdread-ring.py` convertit les deux traces en journaux DSY3
pour `desync log --domain cdread --entry 4 --header 4 --prefix`.
Après suppression des rappels consécutifs du même LBA, les deux
lecteurs parcourent les 498 mêmes secteurs de 1‑2. Le premier
arrive aux trames du film 5128 HLE et 5129 2.4.2 et le dernier à
5332 HLE et 5333 2.4.2. L'appel 2.4.2 suivant à 5333 vise le
premier secteur hors transfert, `$0A02`.

La sortie secrète manque toujours dans l'essai mixte. Les images
de la trame du film 5800 montrent les deux joueurs devant le lit
et les soldats. À 6000, la référence avance au-delà du lit et
le natif reste sous celui-ci. La planche comparative est
`film4236-mixed/compare.jpg`. Le rapprochement des accès CD
permet de chercher l'écart de simulation ou de phase d'entrée
dans cette fenêtre. Le binaire de travail est produit par
`build-ck242-trial.py`. Le runtime m0boy partagé conserve son
timing.

Le balayage de phase `build-ck242-phase.py` restaure le même
état avant la dernière lecture de 1‑2. Il modifie la durée de
livraison des 279 secteurs à partir de `$08EB`, avec les entrées
originales. Les essais −2 et +2 trames se terminent sans aucune
demande du FAD `$2B7A`, que la référence lit à 7322 après la
sortie secrète. Le balayage a été arrêté après ces deux essais.
Reprendre par une capture des appels d'interrogation de manette
de Saturnus 2.4.2 autour des trames 5500–6000, et les lectures
SMPC côté natif. Tester le rejeu aligné sur la ligne 254
(`DEEPEEL_SAT_CAPTURE_LINE=254`) pour isoler l'effet de la
frontière d'application des entrées. Le journal de l'essai est
`film4236-stage2-phase.log`, sur le disque Windows.

#### Entrées et apparition de l'écart en 1‑2

La capture `film4236-242-poll/frames-0.tsv` de BizHawk 2.4.2
compte un appel à `InputCallbacks` par trame du film de 5300 à
6100. Ce callback est déclenché quand le SMPC entame l'acquisition
des périphériques. Il précède les lectures d'OREG par le SH‑2.

Le rejeu mixte avec `DEEPEEL_SAT_CAPTURE_LINE=254` produit
`film4236-native-line254-7100.dsy3` et
`film4236-native-line254-polls.tsv`. Le crochet ciblé du binaire
de travail (`build-ck242-poll.py`) ne relève que les lectures
d'OREG2 et OREG3 avec l'identifiant de manette numérique en OREG1.
De 5412 à 6100, le SH‑2 lit les deux octets une fois par trame,
toujours à la ligne 224, depuis les PC `$06010B9A` (OREG2) et
`$06010B92` (OREG3). La ligne 254 ne change donc pas la trame du
film disponible à ces lectures.

`compare-ck242-poll.py` produit deux DSY3 alignés dans le domaine
`smpc_pad`. La référence contient le nombre de callbacks 2.4.2 et
les deux octets de manette calculés à partir du BK2. Le natif
contient le nombre de lectures d'OREG2 et les octets lus sur le
bus. `desync inspect --domain smpc_pad` trouve 689 trames
identiques de 5412 à 6100. Les appels du SMPC de référence pendant
le chargement et les lectures par le SH‑2 natif mesurent des
événements différents, surtout avant 5412.

Le journal CD de cet essai à la ligne 254 donne les mêmes 4039
livraisons (FAD et trame physique) que l'essai mixte précédent.
Aucune des deux captures ne rejoint la sortie secrète. Les images
rapprochées dans `film4236-mixed/dense/comparison.jpg` avancent le
premier écart visuel au fondu d'entrée de 1‑2. Les deux écrans
sont noirs à 5410. L'image native a déjà davantage éclairci à
5430–5470, et à 5500 les positions à l'écran diffèrent près des
cubes WALK. L'écart sous le lit est manifeste à 5850. La différence
de luminosité doit être recoupée avec un état du jeu ou les
registres de fondu, car les deux rendus ne produisent pas exactement
les mêmes couleurs à la fin du fondu.

Les essais de retard de la fin de livraison de 1‑2 à −5 et
+3 à +8 trames n'atteignent pas `$2B7A` dans le rejeu borné à
7000 trames natives. Les résultats sont dans
`film4236-stage2-phase-wide.log`. Le retard de +5 rapproche le
fondu de la référence à 5450, mais éloigne la trajectoire à 5850
(`film4236-mixed/phase5.jpg`). Il ne suffit donc pas à recaler
le jeu.

#### Chronologie du jeu en 1‑1

Les captures mémoire de 2.4.2 normalisent l'ordre des octets par
mot de 16 bits pour comparer les adresses de bus. Les captures
DSY3 `native-score.dsy3` et `ref-score.dsy3`, dans
`film4236-mixed/`, exposent le score HWRAM `$06058CD4` (32 bits
big-endian) dans le domaine `score`. Desync le trouve identique
de 1000 à 3589. Les dix premiers gains tombent aux mêmes trames.
Le gain de 200 points passe de 1540 à 1740 à 3590 en natif et à
3591 dans 2.4.2. Le décompte de fin de niveau crédite le bonus
à 4527 des deux côtés et aboutit à 24 190 en natif et à 24 240
dans la référence. La planche `film4236-mixed/results-4500.jpg`
montre 3:29 et 3:30 au HUD. Le bonus partiel à `$0605C0FC`
vaut 10 450 et 10 500. Il rend compte des 50 points de différence.

Le chronomètre (secondes restantes à `$060587A0`, 16 bits
big-endian) est initialisé à 240 à 2182 en natif et à 2263
dans 2.4.2. Il passe à 239 à 2395 en natif et à 2478 dans la
référence, puis descend toutes les 60 trames environ. Le
décalage de 83 trames précède donc l'écart de score. La dernière
lecture du transfert de 1‑1 dans l'essai mixte est
`$080F` à 2181, alors que le callback 2.4.2 atteint le premier
secteur suivant `$0810` à 2263. Le débit ×2 conservé jusqu'à la
fin de 1‑1 est le premier paramètre à isoler. L'essai suivant
revient dès la trame physique 1600 au calcul de recherche 2.4.2
et à 150 secteurs/s (`film4236-native-cdnormal1600-7100.dsy3`).

Le retour à 150 secteurs/s dès 1600 termine le transfert de 1‑1
à 2261 (`$080F`). Le chronomètre est initialisé à 2262 et passe à
239 à 2475, contre 2263 et 2478 dans 2.4.2. Le bonus final est de
nouveau 24 240 à 4527. Le gain décalé à 3590 reste mesurable.
Les transferts de 1‑2 se terminent toujours à 5332 et le rejeu
n'atteint pas `$2B7A` sur les 7100 trames natives capturées.

Dans les commandes VDP1 de 1‑2, la première commande sprite
marquée `$FF40` fournit des coordonnées comparables de la tête
du personnage. De 5420 à 5444 ses coordonnées et son adresse
de texture coïncident à chaque trame avec la référence avancée
de quatre trames. Le premier appui directionnel de la séquence
est à 5453. Les commandes de sprite mettent ainsi en évidence
le décalage d'animation avant cet appui, indépendamment du fondu.
Les deux rejeux remontent ensuite à 24 740 points avant 5800.
À 5850, la coordonnée Y de la commande est −17 dans la
référence et +30 dans le natif. La référence engrange 500
points de plus avant 6000. Les relevés sont produits par
`compare-ck242-vdp1-player.py` sur les captures clairsemées
`film4236-242-state/state-0.dsy3` et
`film4236-mixed/native-normal1600-state.dsy3`.

La capture dense `film4236-242-jump/state-0.dsy3` et son
équivalent `film4236-mixed/native-jump.dsy3` resserrent la
divergence au niveau du lit. La commande de tête est identique
de 5750 à 5787, diffère de 5788 à 5793, redevient identique de
5794 à 5803, puis diffère jusqu'à la fin de la fenêtre à 5855.
`compare-ck242-jump.py` produit les domaines DSY3 `player`
correspondants. La divergence se retrouve dans les mots HWRAM
`$0605E1BE` et `$0605E1DC`, notamment à 5788 et 5804.
À 5804, Y vaut −4 dans la référence et −17 en natif. Le film
relâche A à 5796 et ne le réactive qu'à 5852. Les deux rejeux
reçoivent donc les mêmes entrées au moment où les coordonnées
divergent de nouveau.

À la reprise, tracer les PC et l'ordre des écritures de ces
deux mots avant 5788 et 5804, et comparer les mises à jour du
personnage et de ses contacts. Le décalage d'animation antérieur
à 5453 et le premier écart de saut sont deux repères mesurés.
Leur lien causal reste à établir. Le débit hybride est un
essai de synchronisation local. Aucun changement de timing CD
n'a été intégré au runtime.

### Test d’horloge audio de R-Type Leo v30

Le programme mesure deux périodes du timer A du SCSP. Il acquitte le bit 6
de MCIPD par MCIRE, puis mesure l’intervalle avec le compteur libre du SH-2
divisé par 128. Les captures DSY3 donnent la valeur calculée par le jeu
à l’adresse `$06082FB8`.

| Capture | Trame du résultat | Valeur calculée |
| --- | ---: | ---: |
| Ymir, BIOS US 1.00a | 831 | 44 145 Hz |
| m0boy, HLE US 1.00a avant correction | 163 | −26 245 Hz |
| m0boy, HLE US 1.00a après correction | 180 | 44 090 Hz |

L’écriture SH-2 dans MCIRE efface désormais les bits demandés dans MCIPD.
La lecture de FRC haut mémorise l’octet bas jusqu’à sa lecture, ce qui
évite de compter un faux tour de compteur lors d’une retenue entre les
deux accès. Le budget 68000/SCSP distingue les horloges maître NTSC des
modes 320 et 352 points. Avec ces corrections, le jeu passe le contrôle
en BIOS HLE. Les valeurs sont des mesures réalisées par le programme
dans les deux émulateurs.

### Chargement de G.BIN dans R-Type Leo v30

Le disque contient `G.BIN` (2 410 120 octets). Le programme le charge à
`$225A8000`, un alias SH-2 de `$025A8000` dans la cartouche RAM de 4 Mio,
puis vérifie sa signature `RTG2`. Sans cartouche, la zone renvoie `$FF`
et les écritures sont ignorées.

Avec `--cart-ram-4m` et le profil HLE US, la surveillance du bus enregistre
`$52544732` à la destination à la trame 713. À la trame 1 100, le jeu a
poursuivi jusqu’à `EFFECTS 98`. Une partie a ensuite été démarrée en mode
`play`. Des défauts graphiques restent à localiser à l’aide du numéro
de trame affiché dans le titre.


### R-Type Leo v30, attract contre Ymir 0.4.1

Captures DSY3 sans entrée, même CUE et cartouche DRAM 4 Mio. m0boy
démarre au HLE US. Ymir exécute le BIOS US 1.00a avec les réglages SMPC
préinitialisés et une horloge déterministe. Le décalage se mesure sur la
scène du jeu. L’entrée de l’attract correspond aux trames 2795 et 3524.
La capture compare la zone 320 × 224 et conserve les états vidéo et SH‑2.

- À l’entrée, 36 331 pixels sur 71 680 diffèrent de plus de 16 niveaux
  sur au moins un canal RGB. NBG2 lit d’abord ses noms de motifs dans la
  banque A0, dont les créneaux excluent cette lecture. Ymir masque cette
  couche. Autoriser artificiellement les accès de NBG2 dans les quatre
  banques fait réapparaître les tuiles parasites dans Ymir.
- À la trame 2821 (3550 côté Ymir), les registres VDP2 utiles au
  rendu hors compteurs de balayage, ainsi que la CRAM, coïncident.
  `SCRCTL=$0606` active les défilements par ligne horizontal et vertical
  de NBG0 et NBG1. En rejouant le même état VDP2 m0boy dans Ymir,
  neutraliser SCRCTL reproduit la disparition du pilier et de la
  partie inférieure du décor.
- Les deux rendus appliquent les tables de défilement par ligne et
  limitent les lectures de noms de motifs aux banques prévues par les
  créneaux configurés. Les captures synthétiques sans table de créneaux
  gardent leur accès par défaut. La temporisation complète des
  lectures de motifs et le défilement vertical par cellule restent à
  modéliser. Sur les états VDP2 des deux trames rejouées, logiciel et
  Vulkan produisent les mêmes pixels. Aucun pixel du décor corrigé
  ne diffère de plus de 16 niveaux par canal de la référence Ymir
  calculée depuis le même état.

### Clockwork Knight : rejeu avec le BIOS US 1.00a réel et en HLE (2026-12-08)

Film 4236M, même disque. Le HLE saute 460 trames de BIOS : le rejeu BIOS
réel s'arrête donc à N + 460 trames pour comparer la même trame de film.
Les images 320 × 224 enregistrées par `--dsy-ppm` sont identiques octet pour
octet aux trames de film 2000 et 5000 (236 559 octets chacune). Ce test
compare l'image seule, pas les domaines DSY3. Les mesures de vitesse
(10,2 ms d'émulation par trame sur les 3 000 premières trames) sont les
mêmes avec les deux BIOS. `deepeel saturn play` accepte désormais `--tas`
et suit la boucle de rejeu, puis rend le pad au clavier à la fin du film.

### CUE à un seul BIN accepté (2026-12-08)

`saturn_image.c` accepte désormais un CUE d'origine à un seul `FILE` (R-Type Leo v30 : 1 BIN, 11 pistes). Les pistes sont placées par
leur `INDEX 01` ; un `PREGAP` (absent du fichier) décale les pistes suivantes, un `POSTGAP` est ignoré. Seule la piste 1 fournit des
données. La TOC diffère du CUE reconstruit par pistes (piste 2 à +150 secteurs, comme sur un vrai disque), d'où une divergence de
capture dès la trame 163 entre les deux ; à utiliser pour toute comparaison Ymir/Yabause du jeu d'origine.

### R-Type Leo, attract : sync depuis le handoff BIOS contre Ymir (2026-12-08)

Méthode : BIOS US 1.00a réel des deux côtés, CUE d'origine, cartouche DRAM 4 Mo. m0boy : `saturn explore --bios-handoff BIOS`
(handoff trame 632, PC `06004000`). Ymir : `ymir-handoff` (variante de `ymir-attract` qui continue de capturer chaque trame après
`YMIR_HANDOFF_PC=6004000`, `YMIR_AFTER=1`), sources dans `ck-sync/r-type-leo/attract/`. Comparaison `deepeel desync mh.dsy3 yh.dsy3`.
Sans handoff, les deux boots BIOS divergent dès la trame 38 (WRAM) : la phase BIOS n'est pas cadencée pareil.

Relevés (aucun classé « fidélité matérielle m0boy » pour l'instant) :
- **Cadence CD** : même séquence de commandes dans `cdlog`, mais m0boy charge le premier bloc de LRAM à la trame 25 après handoff, Ymir à la 10.
  Cause : Ymir fixe le seek à 5 ticks (`kSeekTicks`, commentaire « TODO: calculate realistic seek time ») ; m0boy modélise la mécanique
  Saturnus. Écart de l'oracle, pas un défaut m0boy. Avec `DEEPEEL_SAT_DRIVE_FAST=1` m0boy devient plus lent encore (trame 32) : pas un remède.
- Non classés (état au handoff, Ymir vs m0boy) : RAM son `+30000..3FFFF` non nulle chez Ymir seulement ; VRAM VDP1 avec motifs `55`/`AA`
  chez Ymir seulement (test mémoire BIOS ?) ; WRAM `+024A` `20` contre `80` ; VRAM VDP2 `+0849..` `0D` contre `00` à la trame 2.
- Conséquence : tant que le seek de Ymir n'est pas réaliste, un lockstep trame à trame du jeu est impossible ; piste suivante = Yabause
  (seek plus proche du matériel) ou comparer les cartes mémoire sur des évènements (fin de chargement) plutôt qu'en numéro de trame.

Règle de placement : correctif de fidélité matérielle → m0boy ; le reste → patch de compatibilité séparé.

### Optimisation (R-Type Leo, 0,23×)

`store_bus_byte` ne met plus le `memory_hash` à jour si l'octet ne change pas (bit-identique, capture de 300 trames identique) : gain ≈ 2 %.
Profil : `step_inner` 11,7 %, `saturn_devices_tick` 9,2 %, `store_bus_byte`+`write_bus`+`bus_offset` ≈ 21 %, `swap_side` 4,5 %.
Piste suivante : chemin rapide MMIO/WRAM dans `write_bus` (`bus_offset` résolu par table de pages).

### R-Type Leo, démarrage BIOS : quatre oracles (2026-12-08)

Première trame où WRAM +0x240 est non nul (BIOS US 1.00a réel, CUE d'origine) :

| émulateur | trame |
|---|---|
| m0boy | 38 |
| Ymir | 39 |
| Yabause (libretro patché) | 39 |
| Saturnus (BizHawk Mednafen 1.32.1) | 43 |

- Les quatre ne sont pas alignés : m0boy est en avance d'une trame sur Ymir et Yabause, de cinq sur Saturnus. Observation de l'outil, pas une mesure de matériel.
- Trace des accès (`DP_SATURN_HWTRACE` / `YB_HWTRACE`) : le 2e INTBACK (COMREG $10) est écrit trame 37 chez m0boy, 38 chez Yabause (décalage de numérotation +1 déjà retiré) ; l'avance est donc réelle et se forme avant l'init WRAM.
- Autre écart net : après le démarrage, Yabause relit CR1 du bloc CD en boucle (une seule valeur, $2100) alors que m0boy voit varier le statut CD ; le débit CD diffère entre émulateurs.
- Saturnus : lancer avec `LD_LIBRARY_PATH=~/dev/BizHawk/Assets/dll` (sinon `dlopen` du waterbox échoue) et ne pas tuer le processus par un `head` en tube ; ~15 min pour 1500 trames.
- **Cause isolée** par `deepeel desync spins A.dsy3 B.dsy3` (nouveau : les phases où le PC maître reste dans une fenêtre de 64 octets
  pendant au moins N trames, appariées par adresse de code) : la boucle de délai du BIOS en `$1d3c` (`dt r3` / `bf`, r3 = 3 600 000)
  dure 32 trames (6-37) chez m0boy, 33 chez Ymir et Yabause (6-38). Aucune lecture/écriture de registre n'y a lieu : la trace d'accès
  (`desync hw`) n'avait donc rien à montrer, seule la durée change. L'avance « d'une trame » est entièrement cette boucle.
- **Verdict : m0boy a raison, aucun changement.** `DT` coûte 1 cycle et `BF` pris 3 (Renesas SH-1/SH-2 Software Manual § 6.1.6, repris dans
  `sega.saturn.memory.map/SH2.md`) : 4 cycles par tour, 14 400 000 cycles, trame = 263 x 1716 cycles, soit 31,9 trames, ce que fait m0boy
  (32 trames, 6-37). Le BIOS active le cache (CCR = $01 à `$200003a2`) : la boucle de 4 octets est servie par le cache d'instructions, sans
  accès bus. Ymir ne modélise pas ce cas par défaut (`emulateSH2Cache = false`) : chaque rechargement du pipeline après un `BF` pris relit la
  ROM BIOS (accès 2 cycles), d'où 33 trames. Activé (`ymir-cache`, variante de `ymir-attract`), le cache de Ymir ralentit encore le BIOS
  (nettoyage mémoire 8 trames au lieu de 5, boucle de délai finie après la trame 40) : l'écart est dans le coût d'accès de Ymir, pas dans m0boy.
  Vérifié dans le manuel matériel SH7604 (antime.kapsi.fi/sega/files/sh7604.pdf, copie locale `deepeel-data/sega-docs/`, tableau des instructions) : `DT Rn` = 1 cycle, `BF label` = 3/1 (pris/non pris). Le verdict ne change pas.
- HLE (`--bios-hle us-1.00a`) contre le BIOS réel (handoff) sur R-Type Leo : pas identique à l'entrée du jeu (VRAM/CRAM laissées par le
  BIOS réel absentes, registres SH-2 et pointeurs BIOS en WRAM +$250 différents) ; la première boucle d'attente du jeu (`$0605ddd6`) se termine à
  la même trame 180 des deux côtés, la suivante (`$0605acdc`) sort à la trame 188 en HLE contre 362 avec le BIOS réel (temps CD du BIOS réel).
  HLE n'est donc synchrone que jusqu'à la trame 180 ; ensuite la lecture CD du BIOS réel diverge.
- Les « spins » sans correspondance de `desync spins` sur la fin d'une capture sont la boucle d'attente de VBlank du jeu (PC identique à
  chaque fin de trame) ; Saturnus ne s'apparie pas, il rapporte le PC avec l'autre miroir de cache.

### Rejeu 2026-12-09 : build PGO contre Saturnus

Capture de 3000 trames avec le binaire PGO (`cmake/pgo.cmake`, 10,57 → 8,03 ms par trame,
DSY3 identique au binaire normal sur 1500 trames), comparée à la référence Saturnus :

```sh
deepeel desync cur3000.dsy3 ~/ck-align/saturnus-shift-4400.dsy \
  --offset-a 1643 --offset-b 2346 --domain wram --tolerance 400 --ranges
```

`--search 40` ramène l'alignement à B 2346. Les deux côtés restent à environ 180 octets d'écart
de WRAM (compteurs et timing de bus déjà décrits plus haut) pendant 69 trames comparées. L'écart
dépasse la tolérance à A 1713 / B 2416 : 415 octets, dont 360 octets contigus en
`$01D6F–$01F4B` de la WRAM-H, premier octet A=00 B=1E. C'est le prochain point à expliquer
(tampon ou table écrite par une boucle de copie dont le temps diffère). Observation de l'outil,
pas une mesure de matériel.

Suite du même rejeu. Les 360 octets de `$01D6F–$01F4B` contiennent des mots qui ressemblent à des adresses
`$060Exxxx` : c'est le contenu d'une pile ou d'une table de retours, donc une phase d'exécution différente
au moment de l'échantillon, pas une écriture de logique divergente. Masqué avec `--ignore wram:1d00-1fff`,
l'écart suivant est à A 1793 / B 2496 (1926 octets) : une série de blocs de 13 octets tous les `$40` à
partir de `$363DD` (A=`$20`, B=`$00`), soit des lignes de 64 octets d'un tampon texte ou tuiles rempli
par m0boy avant Saturnus. À expliquer : l'ordre de la boucle de remplissage par rapport à la trame.

Cause de l'écart A 1793 / B 2496 : `DEEPEEL_SAT_WATCHW=060363c0:80` attribue les écritures de `$060363C0…` à une boucle
d'effacement par `MOV.L` (PC `$06003784`, un mot toutes les 8 unités d'horloge), exécutée à la trame 1792 côté m0boy.
L'échantillon A 1793 tombe au milieu de cette boucle (les octets non encore effacés valent encore `$20`) ; côté
Saturnus l'échantillon B 2496 la trouve terminée. C'est donc un décalage de phase de la boucle par rapport à la
limite de trame, de l'ordre de la durée de la boucle, et pas une divergence de logique : les mêmes octets
finissent à `$00` des deux côtés. Même famille que le coût des accès bus déjà mesuré plus haut.

Même rejeu avec `--tolerance 3000 --search 20 --ignore wram:1d00-1fff` : la phase de la scène de la trame 1793
est absorbée et les deux captures restent appariées jusqu'à la trame comparée 1115 (A 2758). Là l'alignement saute
de B 2345 à B 2390 en trois étapes (+20, +10, +15 trames ; écart échantillonné 1089 → 100) : m0boy est 45 trames
logiques en retard sur Saturnus à cet endroit, c'est-à-dire la même zone que le chargement CD décrit plus haut
(trame physique 2770, crash initial). La suite reste appariée jusqu'à A 2851 / B 3596 (3004 octets). Le décalage
de 45 trames est le premier écart de rythme à expliquer (durée d'un transfert CD ou d'une décompression).

Relevé CD autour de ce saut (`desync log --saturn-cd --from-a 2300 --from-b 3050 --only-op 10 --only-op 11`) :
les commandes Play et Pause sont identiques des deux côtés, aux mêmes durées, avec un décalage constant de 732 trames
entre A et B.

| Commande | A | B | Décalage |
|---|---|---|---|
| Play FAD `$064F`, 219 secteurs | 2552 | 3284 | 732 |
| Pause | 2648 | 3380 | 732 |
| Play FAD `$072A`, 230 secteurs | 2650 | 3382 | 732 |
| Pause | 2749 | 3481 | 732 |

Le rythme du CD est donc synchrone à la trame près (96 puis 99 trames de lecture des deux côtés). L'écart de
44 secteurs d'un relevé précédent venait d'un point de départ `--from-b` mal choisi (3350 au lieu de 3332) ; ce n'est
pas un défaut de m0boy. Le saut d'alignement de 45 trames vu par `desync --search` a donc une autre cause que le CD
(rythme de calcul entre deux chargements, à chercher après A 2758).

Avec l'alignement fixé sur le chargement CD (`--offset-a 2552 --offset-b 3284`, décalage 732, mêmes masques
`--ignore wram:1d00-1fff --ignore wram:36000-37fff --tolerance 3000`), les deux captures restent dans la tolérance
jusqu'à A 2759 / B 3491, soit 10 trames après la dernière Pause (A 2749). L'écart est alors de 5229 octets, dont
environ 5000 en `$46960–$47E2x` de la WRAM-H avec A=`$01`, B=`$00` sur des runs réguliers (table de drapeaux ou de
collisions du niveau, que m0boy a déjà écrite au moment de l'échantillon et pas Saturnus). Premier écart causal à
expliquer : qui écrit cette table et à quelle trame logique (`DEEPEEL_SAT_WATCHW=06046960:80`), puis si la phase de
la boucle d'écriture ou une vraie divergence de données la sépare de Saturnus.

Écrivain de la table `$46960…` (`DEEPEEL_SAT_WATCHW=06046960:40`, 2800 trames) : à la trame 2757 le SH-2 écrit 64
octets depuis `$0601B13C` et `$0601B14A`, puis à la trame 2758 63 octets depuis `$06011234` plus un depuis `$0601124E`.
`$06011234` est la boucle de copie du décompresseur déjà identifiée plus haut (9 cycles chez m0boy contre 52 chez
Saturnus pour un passage entre deux octets d'un même token). Le premier écart hors tolérance après le chargement CD
est donc le même défaut de coût que celui de la boucle de décompression : Saturnus avance moins vite dans la table au
même instant, et les runs `$01`/`$00` sont la partie déjà décompressée côté m0boy. Une correction passe par le modèle
de coût de cette boucle (accès bus de la copie), pas par la logique du jeu.

### Coût du bus B (2026-12-09)

m0boy facturait 1 cycle un accès SH-2 au bus B ($05A00000–$05FDFFFF : SCSP, VDP1, VDP2, SCU), alors que Saturnus facture
2 × 20 cycles par lecture et 2 plus 3 par écriture. Essai optionnel (désactivé par défaut) dans m0boy :
`DEEPEEL_SAT_BBUS_READ=N` et `DEEPEEL_SAT_BBUS_WRITE=M` ajoutent N et M cycles à l'instruction qui accède à cette plage.

Mesure sur Clockwork Knight 4236M contre la référence Saturnus (`Play Disc FAD $064F`, trame A, comparée à B 3284) :

| Réglage | Trame A du Play | Écart au décalage initial (703) |
|---|---|---|
| sans coût | 2552 | 29 trames |
| lecture 36 / écriture 4 | 2584 | 3 trames |
| lecture 33 / écriture 4 | 2582 | 1 trame |
| lecture 39 / écriture 4 | 2586 | 5 trames |

Avec lecture 33 et écriture 4, `desync --offset-a 1643 --offset-b 2346 --domain wram --tolerance 400 --search 20
--ignore wram:1d00-1fff --ignore wram:36000-37fff` reste apparié jusqu'à A 2829 / B 3530 (1184 trames comparées)
avec un seul réalignement d'une trame, contre 69 trames comparées sans coût. À tolérance 3000 la capture de 3000 trames
va au bout sans desynchro. Le saut de 45 trames et l'écart de la table `$46960` disparaissent. C'est une observation de
l'outil face à Saturnus, pas une mesure de matériel. Le réglage reste en option tant que les autres captures
(Bomberman, Sonic Jam) n'ont pas été rejouées avec lui.

### Clockwork Knight, Ymir avec manette (2026-12-09)

`tools/ymir_hwtrace` rejoue maintenant une manette : `YMIR_PAD=FICHIER` (2 octets par trame, masque natif deepeel : 1 haut, 2 bas, 4 gauche,
8 droite, 0x10 A, 0x20 B, 0x40 C, 0x80 Start, 0x100 X, 0x200 Y, 0x400 Z, 0x800 L, 0x1000 R). Conversion d'un BK2 : `bk2pad.py` (colonnes BK2
`Up Down Left Right Start A B C X Y Z L R`). Capture de 1200 trames du film 4236M faite (BIOS US 1.00a, CUE d'origine) ; m0boy avec le même
BIOS et `--dsy-pad`. Premier `desync` : divergence dès la trame 1 (cdlog, VDP2) comme pour R-Type Leo : les deux boots BIOS ne sont pas
cadencés pareil ; la suite passe par le handoff BIOS et la comparaison sur évènements (seek CD fixe de Ymir). Non encore dépouillé.
Handoff Clockwork Knight (PC `06004000`) : m0boy à la trame 635, Ymir à la trame 1124 (BIOS US 1.00a, mêmes entrées). L'écart de 489 trames avant le
jeu est trop grand pour un lockstep ; la WRAM basse (zone BIOS, +0000..) diffère dès la première trame comparée. Cause du retard Ymir non isolée
(candidat : lecture CD plus lente côté Ymir ou test de disque BIOS différent). À traiter par `desync spins` sur la phase BIOS.
Correction (`desync spins`, captures complètes sans handoff) : le « handoff trame 1124 » d'Ymir n'est pas le premier passage du jeu. Ymir exécute déjà la
boucle d'attente du jeu `060346d2..060346e8` dès la trame 497, m0boy (handoff 635) y est à la trame ≈ 647 : m0boy est environ 150 trames en retard sur
Ymir au démarrage du jeu, pas en avance. Le PC `06004000` est atteint à nouveau plus tard par Ymir (rechargement) ; pour Clockwork Knight il faut
un handoff sur `060346d2` (boucle d'attente) plutôt que sur `06004000`. En capture complète avec `--bios` (sans handoff), m0boy reste figé de la
trame 76 à 1200 sur `060402e6` : le boot BIOS réel ne démarre pas le jeu dans ce mode (à examiner).
Essai de calage (handoff Ymir sur `060346d2` trame 483, m0boy handoff 635, `--offset-a` 10 à 14, WRAM basse ignorée) : aucune phase ne tient, WRAM
(~1200 octets) et `cdlog` divergent dès la première trame comparée. Le journal CD diffère (seek fixe d'Ymir) ; un calage trame à trame de ce jeu
exige de comparer sur évènements. `desync --search` plantait (libération de trames B non lues dans `drift_search`) : corrigé.
Boot BIOS réel de m0boy sur Clockwork Knight (sans handoff) : à la trame 100 le journal CD de m0boy est plein de commandes (91 octets différents sur
4112 contre un journal vide chez Ymir, déjà dans le jeu), le PC reste dans `060402e6` (zone chargée en `06040000`, pas le jeu). Le BIOS de m0boy tourne
donc encore dans sa séquence de lecture disque / lecteur CD au lieu de lancer le jeu. Piste : comparer la TOC du CUE reconstruit (pistes 2 et 3 audio,
INDEX 01 à `01689C` et `017628` chez Ymir) à celle que m0boy présente au BIOS ; le handoff HLE masque ce défaut.

**Cause du blocage `060402e6` trouvée (2026-12-09)** : sans `--tas`, m0boy démarre avec une SMPC neuve (STE = 0, horloge non réglée), donc le BIOS
réel affiche son écran de langue / horloge (`06040000`) et attend une touche : comportement d'une Saturn à pile vide, pas un défaut. Le premier
INTBACK le montre (OREG0 = `40` chez m0boy, `c0` chez Ymir dont `ymir_hwtrace` charge STE = 1). Avec `--tas FILM` l'horloge initiale du film règle STE
et le BIOS démarre le jeu (boucle `060346e8` à la trame 647). Les captures `--dsy-pad` sans `--tas` ne règlent pas l'horloge : utiliser `--tas`.
Reste l'écart de durée du BIOS : la phase `0601120e..0601125c` (logo) finit à la trame 507 chez m0boy contre 343 chez Ymir (≈ 160 trames).
Logo BIOS (m0boy, `--tas`, trames 100-200) : ≈ 1000 itérations par trame de boucles de division matérielle (`0603a8a4`, `0603a754`, registres DIVU
`FFFFFF00/04/10/14`) ; la trace d'accès d'Ymir (`region()` de `ymir_hwtrace`) n'inclut pas l'on-chip SH-2, donc pas de comparaison possible. Le DIVU de
m0boy est instantané (pas de latence de 39 cycles, `sh2.c` `divu_write`) : un écart de cadence du logo vient plutôt du nombre d'itérations (quotient
dépendant d'une horloge ou d'un compteur FRT) que de la latence. À faire : tracer l'on-chip côté Ymir et comparer les valeurs lues de FRT/DIVU.
`ymir_hwtrace` : `YMIR_COUNT_PC=HEX` imprime sur stderr, par trame, le nombre d'exécutions de ce PC (SH-2 maître). Boucle du logo `0603a8a4` : même
cadence des deux côtés (904 itérations par paire de trames) ; m0boy démarre l'animation à la trame 87 et la termine à 295 (208 trames), Ymir de 95 à 332
(237 trames). Le logo n'explique donc pas l'avance d'Ymir au démarrage du jeu (497 contre 647) : l'écart se forme après l'animation (phases
`06011214..0601125c`, lectures disque), à comparer avec le même compteur sur les PC de ces boucles.

**Premier calage utile, Clockwork Knight (2026-12-09)** : `ymir_hwtrace` avec `YMIR_AFTER=1 YMIR_HANDOFF_PC=60346d2` continue à capturer après le handoff
(Ymir trame 483). Comparaison `deepeel desync ckh_m0.dsy3 ckh3_ymir.dsy3 --offset-a 12 --domain wram --baseline --ignore wram:0x1d00-0x2000`
(m0boy handoff 635 sur `06004000`) : la WRAM reste identique pendant 5 trames (la pile BIOS `+1d00..+2000` exclue : 13 octets de pile différents).
Première divergence à la 6e trame comparée : un bloc de 251 octets à `+5ae02..+5af67` rempli côté m0boy, encore à zéro côté Ymir, donc donnée livrée
par le CD à un instant différent (seek fixe d'Ymir contre mécanique modélisée de m0boy). Le décalage de 12 trames est celui qui aligne le plus
longtemps (11 et 13 divergent plus tôt).
En excluant tour à tour chaque plage divergente (boucle d'exclusion automatique), les écarts suivants restent confinés à `+59a00..+5a700` (état de tâche du jeu : 2 à 15
octets par trame, trames 8-10) puis grandissent : la dérive vient de l'instant de livraison des secteurs, que seule une cadence CD commune des deux
côtés peut supprimer. Ce calage n'est donc pas une preuve de fidélité de m0boy ; il borne l'écart au temps de lecture disque.
## Watch Saturnus : points de départ du film et cœur d'origine (0.593.7)

Le film BK2 fixe son état de départ dans `SyncSettings.json` : `InitialTime`
(`2010-01-01T00:00:00`), `UseRealTime=false`, `Language=5`, `Region=1`,
`RegionAutodetect=true`, `ExpansionCart=-1` (auto), `Port1=2` (3D Pad) et
`Port2=1`. Le producteur de référence du watch Saturnus les ignorait
(`SyncSettings = new()`) : il démarrait donc avec l'horloge de l'hôte et un pad
digital, et le fichier de masques d'un film analogique était relu comme un
bitfield de boutons. `dp_bizhawk_write_saturn_masks` écrit maintenant un en-tête
`SAT1` (mode, langue, validité et secondes RTC) suivi, pour un 3D Pad, de six
octets par trame : boutons, X, Y, L, R. `bizhawk_dsy` applique la RTC par
`StoreSaveRam` (le core Nyma n'expose plus `SetRtc`), règle
`ss.smpc.autortc=0`, `ss.region_default=na`, `PortDevices[0]=3dpad`, mappe le
D-pad et les boutons du 3D Pad, pousse les axes `P1 Analog *` et `P1 L/R`, et
force le mode analogique.

Attention : le watch utilise le wrapper Saturnus de BizHawk 2.11, pas le cœur
2.2.1 qui a enregistré le film. Pour une comparaison stricte, la référence reste
le harness `sat221` (même TOC, `Init(1,-1,1,1)`, `SetupInput({2,1})`,
`SetRtc(1262304000,5)`), dont les hashes WRAM aux trames 600 à 900 sont
identiques d'une exécution à l'autre. Le mode `--reference-only` du watch
affiche une tuile de référence seule, sans candidat m0boy.

#### Layout des boutons BK2 : A/B/C en 4-6, pas X/Y/Z (14 déc., 0.593.9)

`DpSaturnPad.buttons` suit le layout partagé des films BK2 (`bits[1]` dans
`saturn_parse_input`) : `Up Down Left Right Start A B C X Y Z` aux bits
0,1,2,3,7,4,5,6,8,9,10. Le producteur du watch les convertissait comme
`s´ils étaient dans l'ordre non-BK2` (`X Y Z` aux bits 4-6) : A partait sur X,
B sur A, C sur B. Les appuis A des trames 1298, 1302 et 1432 n'arrivaient donc
jamais, et la référence restait bloquée sur la saisie du nom du journal au lieu
de sélectionner Dreams. La conversion correcte est
`{0,1,2,3,6,4,5,7,10,9,8}` (bit noyau → bit fil Saturnus 2.2.1) ; avec elle, la
tuile Saturnus affiche Dreams à 1400 puis l'introduction, et la référence
rejoue le film comme l'enregistreur.

#### NiGHTS 3810M : avance d'une trame du pad sur l'écran journal (14 déc.)

**État mesuré.** Avec le layout BK2 corrigé (`A B C` aux bits 4-6, cf. 0.593.9),
Saturnus 2.2.1 (producteur `satref`) affiche le titre à 980, puis Dreams à 1400
et l'intro de Claris à 1500. m0boy affiche le même titre à 980, mais reste sur
« Select Diary / LOAD » et y tape « A »/« AA » jusqu'à 2200 au moins.

**Cause locale.** La chaîne du journal s'exécute bien des deux côtés, mais avec
une trame de retard côté m0boy et le gestionnaire `0604936c` tourne alors que
le mot de pad `06047f1e` vaut déjà `0040` (A) au lieu de `0080` (Start) : il
efface la liste (`06049384` écrit 0 dans `0604952c`) et la boucle se répète à
chaque trame. Les commandes CD (Play `0x96` à 230 vs 231, `0x4ddf ff80` à 707
vs 708, `0x245` à 1037 vs 1036) et la RAM de sauvegarde (mêmes entrées
« NIGHTS », 3 octets d'écart à 1400) sont alignées : ni le CD ni le BUP.

**Relevé.** Les écritures du runner dans `06047f1e` sont identiques en valeur et
en trame (`A` à 1299, `0` à 1300-1301, `Start` à 1302, `A` à 1303). La
construction de la liste, elle, est groupée sur 1299 chez la référence
(`060485b4`, `06048624`, `0604a47a`, `0604a4b8` via `0604a498`) alors que m0boy
l'étale sur 1298/1299/1300 et que son gestionnaire tourne dès 1303 sans
s'arrêter. C'est le cascadeur de tâches qui traite un nœud par passe au lieu
d'une rafale.

**Compensation vérifiée.** Avancer le pad d'une trame à partir de la phase
journal (`DP_TAS_PAD_SHIFT=-1 DP_TAS_PAD_SHIFT_FROM=1100`) fait lire `Start`
au gestionnaire et restaure la référence : Dreams à 1400, Claris à 1500,
identique à Saturnus jusqu'à 1600 (comparaison des captures 1400/1450/1500/
1550/1600). Avant 1100 aucun bouton n'est décalé, donc le Start du titre (986)
reste à sa trame. `DEEPEEL_SAT_PADLATCH=1` atteint aussi Dreams mais avec
~50 trames de retard : il ne sert que de diagnostic.

**Commande watch bornée** (auto-fermeture à 1600) :

```sh
cd output/nights
DP_TAS_PAD_SHIFT=-1 DP_TAS_PAD_SHIFT_FROM=1100 DEEPEEL_SAT_NO_DSY=1 \
  ../../build-nolto/deepeel desync watch --platform saturn \
  --rom "Nights into Dreams... (USA) (with 3D Control Pad) (RE).cue" \
  --movie ../../build/tasdb/movies/2080/3810M/nye-nightsintrodreams-alllevels.bk2 \
  --bios ../../m0boy/roms/saturn/"Sega Saturn BIOS v1.00a (1995)(Sega)(US)(M6).bin" \
  --reference-producer ./satref --frames 1600
```

Le watch transmet `DP_TAS_PAD_SHIFT`/`_FROM` au candidat. Le correctif de fond
reste dans m0boy : faire traiter la rafale de nœuds du cascadeur de tâches dans
la même passe, plutôt qu'un nœud par trame.

#### NiGHTS 3810M : décalage d'une trame des états internes (15 déc.)

En plus de la compensation pad (section du 14 déc.), la campagne d'instrumentation
a localisé un décalage d'une trame dans les machines à états du jeu :

- copie du module `060C0000` par le loader `06006f66` : trame **1040** chez
  m0boy contre **1041** chez Saturnus 2.2.1 ;
- contexte de fichier `06067290` (champ destination `0x060c0000`) installé
  trame 1037 chez m0boy contre 1036 chez Saturnus (m0boy en retard d'une trame) ;
- exécution du module journal (code `06045xxx` identique) : trame **1298** chez
  m0boy contre **1299** chez Saturnus ;
- pompeur son `06004bae` appelé deux fois trame 1298 chez m0boy (bloqué sur
  `gbr+3` jusqu'à l'acquittement `06004980` vers la phase 433 k), jamais appelé
  trame 1295-1300 chez Saturnus ;
- nœud 4 de la cascade journal (`0604a4b8`) créé trame 1300 chez m0boy contre
  1299 chez Saturnus ; le gestionnaire lit alors `A` au lieu de `Start` et efface
  la liste (`0604952c`).

Ce qui a été éliminé par la mesure :

- profils SH-2 Saturnus (`DP_SAT_COMPAT=saturnus`) et Ymir ;
- phases VBlank IN (`DEEPEEL_SAT_VBLANK_OFFSET` ±1/±2 lignes) et VBlank OUT
  (lignes 7/9/10) ;
- `DEEPEEL_SAT_INTBACK_NOWAIT`, `DEEPEEL_SAT_INTBACK_DELAY` 100 k/200 k/300 k ;
- horloge son `DEEPEEL_SAT_SND_RATIO_PCT` 98/102/105/110 % ;
- pacing des secteurs CD 80→140 % (`CD_SECTOR_CYCLES`) et délai de seek
  `DEEPEEL_SAT_CD_EXTRA_DELAY` jusqu'à 478 660 cycles ;
- variables d'état `gbr+34` (`060ffc22`), `gbr+110`, `gbr+116` (`060ffc74`),
  file `060ffc74/76`, état du loader `0606719c` ;
- sources et phases d'interruption SCU (`src=1` 14 560, `src=20` ~37 900,
  `src=0` 424 060, `src=11` ~432 600), tables de handlers identiques ;
- maintien du pad deux trames (`DP_TAS_PAD_HOLD`), qui ne débloque que le titre.

Le copy du module ne bouge ni avec le pacing CD ni avec un délai de seek d'une
trame : il est piloté par la machine à états du jeu, pas par l'arrivée des
secteurs. Aucun correctif par défaut n'est donc encore identifié ; la synchro
1600 reste obtenue par `DP_TAS_PAD_SHIFT=-1 DP_TAS_PAD_SHIFT_FROM=1100`, et un
correctif de fond demande une comparaison d'exécution SH-2 instruction par
instruction des deux noyaux.

#### Synthèse de la campagne NiGHTS 3810M (15 déc.)

Ce qui est acquis, vérifié par la mesure :

- **Boutons BK2** : `DpSaturnPad.buttons` suit le layout partagé
  `Up Down Left Right Start A B C X Y Z` (A=bit 4, B=5, C=6, X/Y/Z=8/9/10).
  L'ancienne conversion mettait A sur X ; les appuis A de 1298/1302/1432
  n'arrivaient jamais. Correction `{0,1,2,3,6,4,5,7,10,9,8}` dans `satref` et
  `bizhawk_dsy` : Saturnus 2.2.1 passe le diary, Dreams à 1400, Claris à 1500.
- **Watch borné** : `--frames N` ferme la fenêtre seul quand la plage est finie
  (plus d'attente d'Échap), et le watch transmet `DP_TAS_PAD_SHIFT`/`_FROM` au
  candidat.
- **Sauvegarde, CD, pad** : contenu BUP quasi identique (3 octets, entrée
  « NIGHTS » des deux côtés) ; séquence des Play CD alignée (`0x96` 230/231,
  `0x4ddf ff80` 707/708, `0x245` 1037/1036) ; le pad est bien reçu
  (`pad=0010` à 1431).

Ce qui a été éliminé comme cause du blocage « Select Diary » (mesures) :

- profils SH-2 Saturnus (`DP_SAT_COMPAT=saturnus`) et Ymir ;
- phases VBlank IN (`DEEPEEL_SAT_VBLANK_OFFSET` ±1/±2 lignes) et VBlank OUT
  (lignes 7/9/10) ;
- `DEEPEEL_SAT_INTBACK_NOWAIT`, `DEEPEEL_SAT_INTBACK_DELAY` 100-300 k ;
- horloge son `DEEPEEL_SAT_SND_RATIO_PCT` 98-110 % ;
- pacing CD 80-140 %, délai de seek, `DEEPEEL_SAT_CD_EXTRA_DELAY` ;
- maintien du pad deux trames (`DP_TAS_PAD_HOLD`) ;
- variables d'état `gbr+34/74/76/110/116`, contexte fichier `06067290` ;
- SMPC/SF des commandes `0x19/0x1A` : commande et libération **identiques**
  (phase 388 28x → 388 94x, ~660 cycles) ;
- sources/phases d'interruption SCU et tables de handlers : identiques.

Ce qui a été **exonéré** : la copie du module journal. Premier octet à
1040/1041, mais **dernière écriture identique trame 1043** des deux côtés
(16 387 octets, même quota par passage).

Point restant, localisé : la tâche `06047f68` (entrée du journal) démarre à la
**même trame 1294** des deux côtés, mais pousse le nœud à **1298** chez m0boy
contre **1299** chez Saturnus. En trame 1298, Saturnus passe 86 % du temps
dans les boucles de copie `06047e00/e20`, m0boy seulement ~29 % et fait autre
chose.

La piste « coût Work RAM » a été **testée et écartée** : un coût réglable
(`DEEPEEL_SAT_WRAM_COST`) ajouté sur les accès lecture/écriture WRAM à 8 puis
16 cycles supprime toute entrée de `06047f68` sur 1280-1340 et produit des
écrans noirs à 1400/1500. Et `docs/platform/saturn/cpu/SH2.md` établit que
notre cœur facture **déjà** les bons cycles de bus Saturnus (7 en lecture WRAM,
4 en écriture) ; le `ExtBusCounter * 16` de `ss.cpp` est la comptabilité de
contention inter-CPU, pas un tarif par accès. Patch retiré.

#### Fade du titre : présent, mais son fade-in part ~16 trames tôt

Le fade est le **color offset VDP2** (COAR/COAG/COAB,
`vdp2_regs[0x115/0x117/0x119]`, +8 toutes les 2 trames). Luminance moyenne des
tuiles, Saturnus vs m0boy :

| trame | Saturnus | m0boy |
|---|---|---|
| 912 | 0,00 | 0,36 (début) |
| 928 | 0,33 (début) | 5,86 |
| 944 | 5,47 | 15,94 |
| 976 | 32,02 | 58,34 (saturé) |
| 988 | 54,45 (pic) | 58,18 |
| 992 → 1008 | 45,3 → 9,5 | 48,5 → 10,2 |

Le **fade-out est synchronisé** (déclenché par le Start du film à 985) ; seul
le **fade-in** démarre 16 trames tôt, sature 16 trames tôt, puis tient le
maximum jusqu'au même fade-out. Ce n'est pas un rendu manquant : c'est
l'entrée de l'écran titre qui est en avance.

Cause amont : la lecture CD des données du titre arrive en avance.

| Play (FAD) | Saturnus | m0boy | écart |
|---|---|---|---|
| `12c7 0080` | 524 | 526 | +2 |
| `1372 0080` | 619 | 609 | −10 |
| `0b16 0080` | 644 | 633 | −11 |
| `0253 0080` | 679 | 663 | −16 |
| `4ddf 0080` | 706 | 688 | −18 |
| `4ddf ff80` | 708 | 707 | −1 |
| `1d8f 0080` | 752 | 747 | −5 |
| `02ea 0080` | 801 | 789 | −12 |
| `0263 0080` | 818 | 806 | −12 |
| `0b2e 0080` (titre) | 875 | 862 | −13 |
| `0245 0080` | 1036 | 1037 | +1 |
| `0c2f 0080` | 1044 | 1043 | −1 |

Le décrochage démarre au Play `1372` (premier après la grosse lecture `12c7`),
ce qui désigne le **rythme des secteurs** comme levier. Balayage de
`DEEPEEL_SAT_CD_SECTOR_PCT` (pacing secteur expérimental) :

| % | `1372` | `0b2e` |
|---|---|---|
| 100 | 609 | 862 |
| 95 | 612 | 866 |
| 90 | 614 | 868 |
| 85 | 618 | 873 |
| 83 | ~618 | ~874 |
| 82 | ~618 | ~874 |
| 81 | ~618 | ~874 (flux instable) |
| 80 | ~618 | flux cassé |

La courbe sature vers 83-81 % sans atteindre les cibles 619/875, à la limite de
stabilité du flux ; le levier déplace bien les trames mais ne suffit pas à lui
seul. Patch expérimental retiré, aucun réglage CD n'est promu par défaut.

Rejeu de synthèse (synchro vérifiée 1400→1600) :

```sh
cd output/nights
DP_TAS_PAD_SHIFT=-1 DP_TAS_PAD_SHIFT_FROM=1100 DEEPEEL_SAT_NO_DSY=1 \
  ../../build-nolto/deepeel desync watch --platform saturn \
  --rom "Nights into Dreams... (USA) (with 3D Control Pad) (RE).cue" \
  --movie ../../build/tasdb/movies/2080/3810M/nye-nightsintrodreams-alllevels.bk2 \
  --bios ../../m0boy/roms/saturn/"Sega Saturn BIOS v1.00a (1995)(Sega)(US)(M6).bin" \
  --reference-producer ./satref --frames 1600
```

#### État final de la campagne

- Synchro 1600 trames **obtenue avec compensation** `DP_TAS_PAD_SHIFT=-1
  DP_TAS_PAD_SHIFT_FROM=1100` : tuiles identiques 1400/1450/1500/1550/1600,
  feed `vframe 1600 total 1600 done 1`, fenêtre fermée seule.
- Synchro **sans** compensation : non obtenue. Le nœud journal est poussé à
  1298 au lieu de 1299 et le gestionnaire lit A au lieu de Start.
- Causes écartées par la mesure : Work RAM, sauvegarde, CD (pacing 80-140 %,
  seek, délai), pad, profils SH-2, VBlank IN/OUT, INTBACK, horloge son,
  SMPC/SF, copie du module journal, contexte fichier, sources IRQ SCU.
- Reste : une divergence de phase intra-trame de l'ordonnanceur principal sur
  la tâche `06047f68` (fenêtre 1294-1299), visible aussi en amont sur le
  fade-in du titre via la lecture CD `0b2e` (−13 trames). Un correctif par
  défaut demande une comparaison d'exécution SH-2 instruction par instruction
  des deux noyaux sur cette fenêtre.
- Arbre propre (seul `saturn_nvram.c`, changement Windows préexistant) ;
  `ctest --test-dir build-nolto -R saturn` : 27/27.

#### NiGHTS 3810M : divergences matérielles au niveau du TAS (recherche, 15 déc.)

Consigne retenue : chercher les vraies divergences matérielles qui déplacent le
TAS, pas régler octet par octet ; le cycle à cycle viendra plus tard.

**Séquence CD : même programme, cadence en avance.** Les 20 commandes `1080`
(Play) du film jusqu'à 1600 sont **identiques, dans le même ordre**, des deux
côtés ; seule leur trame d'émission diffère :

| Play (FAD) | Saturnus | m0boy | écart |
|---|---|---|---|
| `0096` | 231 | 230 | −1 |
| `00a6` | 494 | 493 | −1 |
| `00aa` | 498 | 498 | 0 |
| `12bb` | 504 | 504 | 0 |
| `12c7` | 524 | 526 | +2 |
| `1372` | 619 | 609 | −10 |
| `0b16` | 644 | 633 | −11 |
| `0253` | 679 | 663 | −16 |
| `4ddf` | 706 | 688 | −18 |
| `0b2e` (titre) | 875 | 862 | −13 |
| `0245` | 1036 | 1037 | +1 |

L'avance se construit d'environ **une trame par Play** à partir de `1372` :
le programme du jeu avance plus vite, ce n'est pas une commande CD différente.

**Boucle de copie : écart CPU/B-bus mesuré.** La tâche journal `06047f68` copie
en 32 bits de la Work RAM basse vers la **VRAM VDP1** (`r2 = 25C65000` à la
trame 1297) par `06047e00`/`06047e20`. Comptage des itérations :

| trame | Saturnus (`e00`/`e20`) | m0boy (`e02`/`e24`) |
|---|---|---|
| 1297 | 3 047 | 8 402 |
| 1298 | 11 531 + 5 811 | 6 174 + 10 170 |
| 1299 | 4 359 (fin) | 0 (déjà fini) |

Le **total est le même** (≈24 750 itérations) : m0boy finit une trame plus tôt.
Coût mesuré par itération (fetch de la boucle) : Saturnus **11 cycles**, avec un
événement à ~70 cycles toutes les 4 itérations, soit ≈**25,7 en moyenne** ;
m0boy **7 cycles**, avec 14 toutes les 4 itérations, soit ≈**8,75**. Facteur ≈3.

Cause matérielle identifiée : une écriture CPU 32 bits vers la VRAM VDP1 coûte
**11 cycles** chez Saturnus (`scu.inc` `SCU_FromSH2_BusRW_DB` →
`BBusRW_DB`, `SH32=false` pour la première moitié 16 bits, `SH32=true` pour la
seconde donc gratuite), **5** vers la VDP2, **19 puis 13** vers la SCSP.
m0boy ne facture **rien** pour les écritures B-bus (`bbus_write_cost()`
valait 0 par défaut). C'est une vraie divergence matérielle, pas un réglage.

**Pourquoi on ne l'active pas encore.** En ajoutant ces coûts
(`DEEPEEL_SAT_VDP1_WRITE=11`, `DEEPEEL_SAT_VDP2_WRITE=5`, SCSP 0 ou 19+13) le
rejeu **retarde de ~180 trames** : Play `1372` à la trame 800/806 contre 619,
écran noir à 1400. La facturation plate `bus_occupy` ne reproduit donc pas la
sémantique de Saturnus (écriture **postée**, `write_finish_timestamp` /
`MA_until`, découpage 32→2×16 bits, recouvrement avec le pipeline). Les volumes
d'accès, eux, concordent (ex. rafale VDP1 de la trame 67-68 : 43 248 écritures
8 bits des deux côtés). Il faut modéliser ce mécanisme fidèlement — travail
cycle à cycle à ouvrir plus tard, comme convenu.

**Divergence de démarrage.** Le BIOS/CD est ~5 trames en avance chez m0boy
(commandes `0100` à 39 vs 44, rafales VDP2/VDP1 aux mêmes volumes mais 5-6
trames plus tôt), puis l'écart se réduit à 1 trame à la commande `7500`
(224 vs 225). C'est une piste distincte de la boucle de copie.

État : patch expérimental B-bus retiré, arbre propre (seul
`saturn_nvram.c`, changement Windows préexistant), `ctest -R saturn` 27/27.

#### Timings B-bus : vérification documentaire et placement (15 déc.)

**Ce que dit la documentation officielle Sega.**

- [SCU Final Specs, ST-210-110194, précaution 32](https://antime.kapsi.fi/sega/files/ST-210-110194.pdf#page=13) :
  une lecture CPU de 8 ou 16 bits sur l'A-bus ou le B-bus déclenche une
  transaction externe de 32 bits ; une écriture conserve sa largeur. Les
  lectures d'octets consécutifs prennent donc plus de temps que les écritures.
- [VDP1 User's Manual, p. 19](https://antime.kapsi.fi/sega/files/ST-013-R3-061694.pdf#page=19) :
  les accès VRAM du contrôleur système et du VDP1 sont arbitrés, et un accès
  CPU « peut attendre plus de dix cycles » selon le moment.
- [VDP2 User's Manual, § 3.3, p. 35](https://antime.kapsi.fi/sega/files/ST-058-R2-060194.pdf#page=35) :
  pendant l'affichage, un accès VRAM du CPU attend le créneau du motif de
  cycles ; une lecture suspend le CPU jusqu'à sa disponibilité, et une
  écriture utilise le tampon d'écriture.
- [SCU User's Manual, figures 3.6 à 3.8](https://antime.kapsi.fi/sega/files/ST-097-R5-072694.pdf) :
  le SCU transfère en 32 bits, mais le B-bus ne va au processeur que par
  unités de 16 bits ; une écriture de 32 bits est donc deux temps de 16 bits.
- [Technical Bulletin #10, précaution 12](https://antime.kapsi.fi/sega/files/Sattechs.pdf) :
  les écritures CPU continues sur l'A-bus/B-bus ont priorité sur le SCU-DMA
  et sont mises en file pendant un DMA : il existe bien un tampon d'écriture
  postée.

La documentation établit donc le **mécanisme** (éclatement 32 → 2×16 bits,
lectures externes de 32 bits, écriture postée et attente d'arbitrage) et
l'**ordre de grandeur** (VDP1 : plus de dix cycles). Elle ne donne aucune
table de latences fixes 11 / 5 / 19+13 : ces nombres sont ceux de
`scu.inc::BBusRW_DB` de Saturnus, pas des constantes Sega.

**Placement.** Le mécanisme est matériel et reste dans m0boy
(`sh2.c`, `SAT_BBUS_WRITE_TICKS`, actif dans le profil matériel) : une
écriture B-bus avance l'horloge de bus du coût de sa cible (SCSP 19, ou
19 + 13 pour 32 bits ; VDP1 11 ; VDP2 5) via `saturn_devices_tick`. Le
profil de compatibilité Saturnus (`SAT_COMPAT_PROFILE=1`) garde son patch
calibré : y appliquer les coûts pleins fait basculer un démarrage du BIOS
(premier Play à 399 au lieu de 230), ce qui reste une divergence
CPU/ordonnanceur à instruire séparément.

**Mesure sur 3810M, profil matériel, sans décalage de pad.** Les Play
retrouvent la chronologie de Saturnus jusqu'au premier `4ddf` :

| Play | Saturnus | m0boy (tick B-bus) |
|---|---:|---:|
| `0096` | 231 | 230 |
| `00a6` | 494 | 494 |
| `00aa` | 498 | 499 |
| `12bb` | 504 | 506 |
| `12c7` | 524 | 528 |
| `1372` | 619 | 622 |
| `0b16` | 644 | 647 |
| `0253` | 679 | 678 |
| `12bb` (2e) | 693 | 692 |
| `4ddf` | 706 | 707 |

**Divergence résiduelle identifiée.** À la trame 708, Saturnus émet
`1080 4ddf ff80` (Play répété) puis `11ff` (Pause) à 710. m0boy émet à la
place `5100`/`0000` (sondages) puis commence `61xx`/`06xx`/`62xx` (lecture
de secteur) à 710 : la tâche qui déclenche le Play répété ne part pas. Ce
n'est plus un coût d'écriture : les commandes CD et leur ordre sont
identiques jusqu'à `4ddf`. La boucle de copie du journal
(`06047e00`/`06047e20`) n'est donc pas atteinte à 1297 et la synchro du
film reste ouverte.

**Ancien patch retiré.** L'approximation `reference_sound_write` /
`sound_write_until` (`1efe7e3`, `a026deb`) ne modélisait que l'écriture
SCSP derrière `DEEPEEL_SAT_SOUND_WRITE` ; elle est supprimée au profit du
coût B-bus général. Les tests `saturn_sound_write` et `saturn_vdp2_word`
disparaissent avec elle. `saturn_bus` épingle maintenant SCSP 20, VDP1 12
et VDP2 6 cycles pour un store (état de l'instruction compris).

État : `ctest --test-dir build-nolto -R saturn` 24/24, transferts CD
`0100` à 39 et `7500` à 224 comme avant.

#### Diagnostic de la divergence à 708 : le Start de la trame 706 est manqué

**Cause localisée par les sondes, pas un état CD.** La tâche qui émet le
Play répété (`1080 4ddf ff80 0113`) est déclenchée par l'appui Start du film
à la **trame 706** : l'`INTBACK` de Saturnus échantillonne le pad pendant
cette trame (`f=706 phase=286664`), puis le BIOS écrit le rapport
`0x0080` dans `060ffc54`/`060ffc56` à `f=706 t=428703`. Le bit 7 de
`GBR+0x57` (`060ffc57`) passe alors à 1 ; la routine de service CD
`060b98c0` emprunte `060b98e8` (`mov.w r0,@060d9092` avec `r0=0xff80`),
appelle le polling de requête `06068e18` → `06068c38` → attente CSCT
`0606aae4`, puis libère la requête Play (`0606af44 → 0606c218 → 0606bc0e`)
à la trame 708.

Chez m0boy, le Start est appliqué à la **trame 705** (`input frame=705
pad=80000080`) et déjà relâché en 706 : aucun `INTBACK` n'a lieu pendant
cette fenêtre (le dernier `cmd=10` datait de la trame 677 ; le suivant
tombe à `frame=707 phase=77713`, avec `pad=0000`). Le rapport BIOS écrit à
`frame=707 phase≈429k` vaut donc 0, `060ffc57` reste à 0, `060b98c0`
prend la branche `060b98f8` (attente) et ne libère jamais la requête Play.
m0boy reste alors sur `5100`/`0000` puis passe à `5200`/`5300`/`6100`/
`0600`/`6200` ; la séquence `1080 4ddf ff80` et le nœud journal ne sont
jamais atteints.

**Vérification par décalage temporaire (diagnostic seulement).**
`DP_TAS_PAD_SHIFT=2 DP_TAS_PAD_SHIFT_FROM=700` décale seulement les entrées
autour de 706 : le Play répété `1080 4ddf ff80 0113` est alors bien émis à
la trame 709 (référence : 708), sans autre changement. Le décalage global
`DP_TAS_PAD_SHIFT=±1` n'est pas une correction : il déplace aussi les
Start de 136/986 et tout le calendrier du jeu.

**Écart de temps amont.** Entre le deuxième Play `12bb` et le Play `4ddf`,
m0boy met ~612 000 cycles de plus que Saturnus (~1,28 trame) ;
l'écart se concentre après la dernière lecture de secteur (`6200` :
~3,82 M cycles jusqu'à `4ddf` chez m0boy contre ~3,01 M chez Saturnus,
soit ~6,3 trames contre ~8). Les traces `PCHIT_FETCH`/`REF_PCHIT` montrent
que les deux moteurs n'exécutent pas les mêmes volumes dans les boucles
`06050a30`/`06050880`/`060c1680`/`060c16c0` pendant cette fenêtre (par
exemple m0boy 18 410 passages à `06050a30` à la trame 702, Saturnus 16 091
à `06050880` + 8 465 à `06050a30` sur la même trame ; les compteurs par
entrée de boucle ne sont pas directement comparables sans aligner le PC
exact de boucle). C'est cette perte de ~1,3 trame qui fait rater le Start
d'une trame : elle reste la divergence à instruire (modèle de coût
d'instructions/bus ou ordonnancement des tâches), le Start manqué n'en
étant que la conséquence visible à 708.

Pendant cette campagne, `saturn_cd.c` a reçu temporairement `cpu=%u` dans
la ligne `SATURN_CD_LOG` pour vérifier que les commandes viennent du
maître ; ce champ n'est pas nécessaire au diagnostic ci-dessus et a été
retiré pour laisser l'arbre m0boy propre hors modifications utilisateur.


#### Reprise — fin de lecture CD et modèle de seek Saturnus (14 déc.)

**Statut de fin de flux (m0boy, arbre de travail).** Le wait de ~933 000 cycles
(~2 trames) observé après le dernier `6200` du Play `12bb` venait du statut CD,
pas du jeu : m0boy passait le bloc en `BUSY` dès la livraison du dernier secteur,
alors que le jeu lit `Get Status` ~25 000 cycles après cette livraison et voit
`PLAY` (`$0380`) chez Saturnus. Le jeu enchaîne alors `5100` puis `4800` ; chez
m0boy il voyait `BUSY` (`$0080`) et bouclait sur `0000` jusqu'à `PEND`.

Le modèle de fin de flux reprend maintenant les paliers de `cdb.cpp` :
- le statut reste `PLAY` après le dernier secteur livré ;
- la fin est détectée au rapport périodique court `17712` horloges CD, soit
  **44 927 cycles SH-2** (`CD_CLOCK_TO_SH2(17712)`), ce qui passe le statut à
  `BUSY` ;
- `PEND`/`PAUSE` (et `EFLS` pour une lecture de fichier) arrivent deux rapports
  périodiques plus tard, **2 × 474 495 cycles SH-2** (`187065` horloges CD
  chacun).

`champ end_detect_cycles` ajouté à `SaturnCd` (`saturn.h`), compte à rebours
traité par `saturn_cd_deadline`, `saturn_cd_advance` et `cd_advance_events`,
annulé par les commandes qui remplacent le flux (`04`, `11`, `12`, `play`,
`stream_begin`). Effet mesuré sur `12bb` : dernier `6200` → `4800` en ~8 000
cycles contre 6 640 chez Saturnus (au lieu de ~940 000), et `5000`/`4800`
n'existent plus en double.

**Seek Saturnus : deux termes manquants et le repli 32 bits du binaire
(m0boy, arbre de travail).** En comparant les dates de livraison du premier
secteur (`DEEPEEL_SAT_SECDELIV` / `REF_SECDELIV`) on trouvait 291 298 à
382 044 cycles d'avance chez m0boy, même avec le profil « seek Saturnus » :

| Play | écart du 1er secteur (réf. − m0boy) | cause |
|---|---:|---|
| `12c7` (delta 0) | +382 044 | deux temps de secteur manquants |
| `1372` (delta 0) | +382 044 | idem |
| `0b16` (delta 2166) | +291 298 | idem + terme de course |
| `0253` (delta 2259) | +291 283 | idem |

La chronologie réelle de `cdb.cpp` ajoute **4 temps de secteur** au total
(`SEEK_START` en met 2, le passage `SEEK` → `PLAY` puis la première lecture
`PLAY` en ajoutent 2 avant la livraison) là où m0boy n'en comptait que 2. Le
terme de course, lui, est calculé par Saturnus en 32 bits : pour un delta de
2166 le produit `abs(delta) * (44100 * 256)` déborde et le binaire divise la
valeur repliée comme un non signé (terme 4 964 horloges au lieu de 40 755), alors que m0boy
faisait le calcul en 64 bits. Le profil de replay calcule désormais
`(uint32_t)distance * 44100 * 256 / 300000 / 2` et
`256000 + 4 * temps_secteur + course`. Les dates de livraison tombent à ~220
cycles de la référence (arrondi d'horloge et latence de commande), et les
intervalles entre Plays se resserrent :

| Intervalle | Référence | m0boy après correctif | Écart |
|---|---:|---:|---:|
| `00aa` → `12bb` | 6,39 tr. | 6,55 tr. | +0,17 |
| `12bb` → `12c7` | 19,90 | 20,72 | +0,82 |
| `12c7` → `1372` | 94,89 | 94,86 | −0,03 |
| `1372` → `0b16` | 25,69 | 25,68 | −0,02 |
| `0b16` → `0253` | 34,95 | 32,14 | **−2,81** |
| `0253` → `12bb` | 13,22 | 13,89 | +0,67 |
| `12bb` → `4ddf` | 13,72 | 13,47 | −0,25 |

Les premiers Plays tombent désormais aux trames 506/527/622/647/679 contre
504/524/619/644/679 chez Saturnus (l'étiquette de trame dépend de la phase de
début), et le premier `4ddf` à 707 contre 706.

#### Divergence restante identifiée : le coût des accès LWRAM

Le seul gros écart d'intervalle restant est `0b16` → `0253` (**−2,81 trames**,
~1,35 M cycles). La trace instruction par instruction de la trame 668 chez
Saturnus et 670 chez m0boy (même état : commande SMPC `0x19`, puis `0x1a`)
montre que le travail entre les deux commandes dure **79 833 cycles** chez
Saturnus contre **29 657** chez m0boy. Les boucles en cause écrivent ou lisent
la **WRAM basse** (`$002FC000`, `$002FF100`, `$002FF880`…) :

| Boucle | Tours | Coût/tour Saturnus | Coût/tour m0boy | Écart total |
|---|---:|---:|---:|---:|
| `$0604AA10` (store long LWRAM) | 3 136 | 14 cycles | 6 cycles | ~25 100 |
| `$0604A8F4` (store long LWRAM) | 430 | ~13 | ~6 | ~3 000 |
| `$0604A9B2` (copie LWRAM) | 430 | ~24 | ~6 | ~7 800 |

Dans `ss.cpp` (`BusRW`), la WRAM basse paie **7 cycles par transfert 16 bits**
(14 cycles pour un accès 32 bits découpé en deux) en lecture comme en écriture,
et `MemWriteRT`/`write_finish_timestamp` font que l'écriture occupe le bus et
retarde le fetch suivant (`MA_until`). Le modèle actuel de m0boy facture toutes
les work RAM comme la WRAM haute (lecture 7 sur miss de cache, écriture 4
arrondie) et ne pose pas `MA_until` sur écriture : une écriture longue LWRAM ne
ralentit presque pas la boucle. S'y ajoutent des écarts mineurs sur les écritures
SMPC (`mov.b` vers `$20100063`/`$2010001f` : +7/+6 cycles chez m0boy contre
+0/+1 chez Saturnus).

Conséquence exacte sur la trame 670 : le travail après `0x19` finit à
`phase=417 944` chez m0boy, avant l'`INTBACK` de `phase≈433 000` qui remet SF
occupé ; chez Saturnus il dépasse ce point et la commande `0x1a` attend la
libération de SF à la trame suivante (`f=669 phase=388 278`). m0boy fusionne
ainsi deux attentes d'une trame (ref. `f=668→669` et `f=669→671`, chez lui
`f=670`), d'où les ~2 trames d'avance. Le Start de la trame 706 reste manqué
dans l'état actuel : le rejeu à 715 émet bien le premier `1080 4ddf 0080 013b`
à la trame 707, mais pas encore `1080 4ddf ff80 0113`.

Prochaine correction : aligner `BusRW` de m0boy sur ces coûts par région (LWRAM
7/14 et attente de fetch sur écriture, HWRAM 7 lecture / 4 arrondi écriture),
puis rejouer la fenêtre 640–710 pour vérifier `0b16→0253` et le Start de 706.

État : `ctest --test-dir build-nolto -R saturn` 24/24 avec les deux
correctifs CD dans l'arbre de travail m0boy ; les modifications ne sont pas
encore commitées côté m0boy ni côté deepeel (documentation seule ici).

#### 15 décembre 2026 — accès direct au cache SH7604, cause du ralentissement et du sol absent

Le frame counter était bon (le rejeu tient ~22,5 ms/trame en moyenne, 12 ms au
titre et ~30 ms en jeu ; aucun blit VDP1/VDP2 au-delà de 100 ms dans les logs
`abnormal blit`), mais l'état du jeu décrochait après la trame ~2026. Les
mesures VDP2/VDP1 ne montraient ni blocage ni temps infini : VDP1 termine
chaque trame (~289 000 cycles, 243 commandes), VDP2 compose en 2–6 ms. Le sol
manquant n'est pas RBG0 : au même état la référence a exactement les mêmes
registres VDP2 (`bgon=031f`, `prina=1,2,7,7`, `prinr=1`, `wctl` NBG3 `8f`) et
RBG0 (priorité 1) est couvert par NBG1 (priorité 2) des deux côtés ; le sol et
les plateformes sont des commandes VDP1 (distordues/scaled, sous-liste à
`$60xx`–`$67xx`) que le jeu n'émet plus quand son esclave est bloqué.

**Cause.** Le SH7604 expose les tableaux du cache en accès direct : région 3
(`$60000000`) adresse/tags, régions 4/6 (`$80000000`/`$C0000000`) données,
régions 2/5 (`$40000000`/`$A0000000`) purge associative. m0boy ne modélisait
que les tags pour le timing et renvoyait 0 pour ces fenêtres. À la trame 2027,
l'esclave NiGHTS appelle `$0600F2F0` avec `r14=$C0000000` et utilise le
tableau de données du cache comme mémoire de travail (pile `r15=$C00007E8`,
matrices/listes). Les lectures tombaient à zéro : le compteur de boucle `r13`
de `$0600F3A2` devenait négatif et la boucle ne se terminait plus. Le maître
attendait alors la capture FRT `ICF` (`$0601F170`, timeout 100 000 tours)
déclenchée par `SINIT` de l'esclave, consommait presque toute la trame en
attente, et le jeu avançait ~5× moins vite (WRAM 2700 ≈ référence 2100–2150 ;
score bloqué à 0, plateformes VDP1 absentes). `REF_HIST`/`DEEPEEL_SAT_HISTF`
et les blocs `sh2s` du DSY ont permis de voir l'esclave passer de
`$06005F9E` à `$0600F3A2` avec `r13` négatif à la trame 2027.

**Correctif (m0boy `sh2.c`, `saturn.h`).** Le cache contient désormais les
données réelles `data[4][16]` par set/way ; les lectures/écritures CPU
remplissent la ligne sur miss, lisent les hits dans le tableau de données,
mettent à jour la ligne sur écriture traversante, et les fenêtres directes
3/4/6 et la purge 2/5 sont implémentées avec la sémantique de `sh7095.inc`
(bit de validité, LRU, adressage par `CCR`). Après correctif, l'esclave ne
reste plus dans `$0600F3A2`, les captures 2079–2700 suivent la référence et le
sol réapparaît. Tests : `test_sh2_isa`, `test_saturn_slave`, `test_saturn_hle`
et `test_saturn_bus` (écarts B-bus attendus inchangés).

**Diagnostics ajoutés.** En debug : `DEEPEEL_SAT_VDPDBG=1|2` (résumés et
commandes VDP1/VDP2), `DEEPEEL_SAT_FRAMEDBG=1` (`frametime f=... phase=advance|render us=...`),
`DEEPEEL_SAT_VDP_SLOW_US` (seuil d'alerte `abnormal blit`, 100 000 µs par défaut),
`DEEPEEL_SAT_VDP2_LAYERDBG=<trame>` (priorités, fenêtres, paramètres de
rotation et comptage des couches RBG/NBG/sprite). Le callback générique
`SaturnProcEvent` remonte les stall/blits anormaux à `deepeel` sans code
Saturn spécifique dans desync.


#### 15 décembre 2026 — coût des lectures B-bus et état de synchro

**Correction matérielle (m0boy `sh2.c`, `saturn.h`).** L'oracle `scu.inc`
(`SCU_FromSH2_BusRW_DB` → `BBusRW_DB`) effectue **deux cycles 16 bits** pour
toute lecture CPU du bus B, quelle que soit la largeur demandée : SCSP
`2 × 24 = 48`, VDP1 `2 × 14 = 28`, VDP2 `2 × 20 = 40`. m0boy sous-facturait
les lectures d'octets SCSP à 24 cycles et les lectures VDP2 à 19, sans coût
VDP1 ; la boucle de décompression qui lit le flux compressé octet par octet
dans la RAM son (`$25a…`) avançait donc trop vite (écart de 10 trames sur la
fin du flux avant `0x138a`). Les coûts sont désormais les valeurs Saturnus
pour les trois régions, toutes largeurs confondues, surcharge
`DEEPEEL_SAT_BBUS_READ` conservée pour les diagnostics. Les écritures B-bus
utilisent la même sémantique d'écriture postée que `write_finish_timestamp` /
`MA_until` (`write_finish[2]` dans `SaturnState`).

**Mesure après correction (profil matériel, sans décalage de pad).** Le flux
de chargement reste calé sur les secteurs Saturnus jusqu'à `0x12c6`, puis le
traitement final est environ **3 trames plus tardif** que Saturnus : le
compteur de la tâche timeline `$060d35b8` repasse à 100 à la trame 1638 au
lieu de 1635, et les tables CRAM basculent vers 1649–1650 au lieu de
1645–1647. La boucle de copie `$06007200` a un coût moyen de ~87,6 cycles
contre ~84,7 chez Saturnus (trace CPU des deux côtés, même chemin de
branchement). La synchronisation complète jusqu'à 5000 trames n'est **pas**
encore obtenue : les captures 2300/2500 montrent un décalage de jeu (saut et
affichage décalés) malgré la correction du ralentissement et du sol. Piste
restante : les ~3 cycles/tour d'écart de la boucle de décompression
(ordonnancement des créneaux de branchement à retard / accès bus pendant le
slot, à trancher avec la trace instruction par instruction des deux cœurs).

#### 15 décembre 2026 — horloge de bus Saturnus : timestamps, parité FetchIF et limites

Comparaison directe des traces instruction par instruction (`REF_MYTRACE` sur
Saturnus, `DEEPEEL_SAT_STEPTRACE` sur m0boy) sur la boucle de décompression
`060071fc..06007230` à la trame 528 :

- Saturnus sépare `timestamp` CPU, `SH7095_mem_timestamp` (horloge de bus
  partagée) et `MA_until` par CPU. Une lecture externe avance
  `mem_timestamp` puis pose `MA_until = mem_timestamp + 1`; une écriture postée
  ne pose `MA_until` que sur la fin de l'écriture **précédente**
  (`write_finish_timestamp + 1`) et n'immobilise pas le CPU elle-même.
- `FetchIF` (sans cache d'instruction) n'applique l'attente `MA_until` que
  lorsque le bit 1 du compteur de programme est nul; aux autres adresses,
  l'attente reste en suspens pour l'instruction suivante.
- L'accès mémoire s'exécute après le `timestamp++` de base de l'instruction :
  `mem_timestamp = max(mem_timestamp, timestamp_corps)`, avec
  `timestamp_corps = timestamp_instruction + 1` (ou + attente appliquée).
  Les expériences `bus_occupy`/`bus_write_charge` avec ce `+1` et la parité
  `FetchIF` ramènent la boucle de décompression à **88 cycles constants**
  (référence : 88) et alignent les événements `060ffc03` (descente à 0xff à la
  trame 644) ainsi que les captures 1000/1400/1600 sur la référence.
- En revanche, ce modèle déplace encore l'ordonnancement des tâches après la
  trame 1600 : la référence entre dans le niveau avant 2000 alors que le
  candidat matériel est déjà en jeu dès ~1960 et diverge à 2000/2300/2500.
  Le compteur `060ffc03` (boucle de pompe `0600497c`) montre que les écritures
  de reset de phase tombent encore sur des trames différentes (écart de 1 à
  7 trames selon les phases).
- Les interlocks de chargement SH-2 du profil matériel (`load_interlock`)
  ajoutent des états absents de Saturnus; les retirer globalement casse
  `test_saturn_native` et déplace le démarrage BIU/CD (premier Play à 428/1477
  selon les variantes). Les essais n'ont donc pas été conservés dans l'arbre :
  `sh2.c` est revenu à l'état de départ de la séance (cache direct, coût des
  lectures B-bus à 48/28/40, `write_finish`), qui reste le seul état vérifié
  sans régression fonctionnelle jusqu'à la trame 1600.

**État vérifié.** Captures 1000/1400/1600 identiques à la référence Saturnus
2.2.1 propre (`sat_refclean`, source de référence non patchée) pour l'état de
départ; la synchro complète jusqu'à 5000 trames **n'est pas obtenue**. La
divergence restante se situe dans l'ordonnancement des tâches de chargement
entre 1600 et 2000, avant les entrées manuelles suivantes. Aucun commit ni push
n'a été effectué ; `test_saturn_bus` et `test_saturn_native` échouent déjà sur
l'état de départ (fixtures de timing obsolètes après les changements de bus).

#### 15 décembre 2026 — fades VDP2 et transition de jeu (fin de séance)

**Le « freeze » du titre et la transition trop rapide sont des fondus VDP2.**
Les fondus vers le noir (titre) et vers le blanc (entrée en jeu) passent par les
registres d'offset couleur VDP2 `$25F80110` (activation `0x7f`) et
`$25F80114/$116/$118` (9 bits signés, pas de 4/trame en entrée et 8/trame en
sortie chez Saturnus). Notre rendu `apply_color_offset()` est conforme ; l'écart
vient du moment où le jeu déclenche/avance ces écritures : le fondu d'entrée du
titre démarre ~12 trames trop tôt chez m0boy (offset `-248` dès la trame 914
contre `-255` jusqu'à 924 puis `-248` à 926 chez Saturnus). Pendant la fenêtre
où la référence est encore noire puis fond, l'image m0boy paraît donc figée.

**Correctifs conservés (m0boy `sh2.c`).**
- horodatage des accès mémoire dans les instructions de délai : la part
  « branche » des états est chargée avant l'exécution du slot, pour que les
  accès mémoire du slot voient le `timestamp` de Saturnus ;
- pour les écritures Work RAM (haute et basse), `MA_until` est porté à
  `timestamp_corps + 1` (`bus_write_wram_topic`), comme `MemWriteRT` ;
- le profil garde le modèle d'horloge Saturnus issu de la séance (lectures
  B-bus 48/28/40, parité `FetchIF`, écritures postées `write_finish`/`MA_until`)
  et ne facture pas les `load_interlock` (absents de Saturnus).

**Mesure après ces correctifs (rejeu 3810M, sans décalage de pad).**
- le diary passe (1500 = intro Claris, 1600 identique à la référence) ;
- le fondu du titre se rapproche : luminance 930 `4,3` contre `1,1` chez
  Saturnus (avant : `6,4`), 950 `17,6` contre `11,4`, 990 `69,8` contre `69,9` ;
- l'écran blanc de transition vers le jeu n'apparaît plus à la trame 1960
  (luminance `38,8` contre `19,4` chez Saturnus, au lieu de `242` avant) ;
- la boucle de copie rapide `060071fc..06007230` passe de 29 à **33 cycles**
  (référence 36) ; il reste ~3 cycles/tour, dus pour partie à `MA_until` sur
  cache-hit (`timestamp + 1`). L'ajout global de cette attente sur les lectures
  Work RAM casse la navigation du diary (titre noir dès 1000) : il faudra le
  combiner avec la sémantique complète de `FetchIF`/branches avant de le garder.

**État.** La synchro complète jusqu'à 5000 trames n'est toujours **pas**
obtenue ; la divergence résiduelle se situe dans la cadence des boucles de
décompression/copie (33 contre 36 cycles) et décale les fondus et l'entrée en
jeu. `test_saturn_bus` et `test_saturn_native` échouent sur l'état de travail
(attentes de timing obsolètes/interlock désactivé pour le profil de rejeu).
Aucun commit/push n'est effectué dans cette séance.

**Correctif watch — gel de l'image pendant le fade (16 déc.).** Le gel observé
vers la trame 915 n'était pas dans le rendu VDP2 ni dans le rejeu : à la
trame 916 la résolution passe en 704 points de large, or `dp_fb_publish`
(`src/gui/fbwatch.c`) refusait toute image au-delà de `DP_FB_MAX_W` (512) et la
laissait tomber silencieusement. La tuile deepeel restait donc figée sur la
dernière image 352×224 (noire, avant le fade) tandis que le rejeu et le
compteur de la fenêtre restaient à ~915 ; la référence, elle, redimensionne
les images haute résolution dans son flux. `dp_fb_publish` applique désormais
le même sous-échantillonnage que `satref` (facteur 2 au-delà de
`DP_MDRF_MAX_W`/`_H`), ce qui restaure les images du fade côté deepeel.
Le rendu du fade lui-même était vérifié par captures : fondu d'entrée encore
~10 trames en avance chez deepeel (trame 914 contre 926 chez Saturnus, hérité
de l'avance du chargeur), fondu de sortie aligné à partir de 992.

#### 16 décembre 2026 — avance résiduelle vers 1900 : boucle de décompression et fade blanc

**Symptôme mesuré.** Le fondu blanc d'entrée en jeu est en avance chez deepeel :
offset couleur positif à 1959 chez deepeel contre 1992 chez Saturnus 2.2.1,
image blanche à 1970 contre 2000, puis descente du fondu décalée. Le début de
la séquence `Spring Valley` (fonction d'init `0602e6f2`) est pourtant aligné à
la trame **1496** des deux côtés.

**Ce qui déclenche le fade (trace Saturnus + deepeel).**
- `0602e6f2` (trame 1496) appelle `060111d0`, puis ne revient à `0602ea5a`
  qu'à la trame **1992** chez Saturnus contre **1958** chez deepeel : ce gros
  chargeur/décompresseur prend 34 trames de moins ici.
- Au retour à `0602ea5a`, la branche vers `0602eb4c` installe le callback de
  fondu `0602edde` dans le nœud de tâche `060d2e2c` (`pc=0602ebee/ebf0`,
  valeur `0602edde`). Le nœud est installé à la trame **1992** en référence
  contre **1958** chez deepeel.
- `0602edde` ajoute **+16 par trame** à l'offset couleur dans la table miroir
  `060ffdf4/f6/f8` (GBR+500/502/504) et écrit aussi directement
  `$25F80114/$116/$118`. Saturnus passe ainsi de 16 (1992) à 255 (2007) ;
  deepeel commence à 16 dès 1959.
- Côté deepeel, la table VDP2 entière (`060ffce0`, 288 octets) est réinjectée
  chaque trame par un **DMA SCU** `060ffce0 → 05f80000` (PC `0600472e`) ; les
  écritures couleur passent donc par le DMA et n'apparaissent pas dans
  `DEEPEEL_SAT_WATCHW`. Côté Saturnus, `REF_FADEWATCH` montre les mêmes
  écritures de table (PC `0602edf6/f8/fa`) et les accès directs aux registres.

**Cause de l'avance : le coût de la boucle `060071fc..06007230` reste faux.**
Compte par trame à 1700 : Saturnus 27 478 itérations, deepeel 31 144 (+13 %).
Trace instruction par instruction des deux côtés (à la trame 1700, même
branche) :
- référence : période **36 cycles constants** par itération ;
- deepeel : 32/33 cycles (32 dans 1 533 tours, 33 dans 740, quelques 29/34
  selon les chemins de branche et les lignes de cache).

Quatre lectures par tour coûtent **1 cycle de moins** chacune chez deepeel :
- `06007200` et `06007220` : `MOV.L @(disp,PC),Rn` (littéraux haute WRAM) —
  référence 2 cycles, deepeel 1 ;
- `0600720c` et `0600722c` : `MOV.L @Rm,Rn` (lecture haute WRAM en cache,
  `r5=060671a0`, `r4=060671bc`) — référence 3 cycles, deepeel 2 (3 quand la
  ligne manque).
Les autres instructions et les créneaux de branchement sont alignés (le
regroupement branche+slot de deepeel redonne les mêmes totaux).

**Pourquoi il manque 1 cycle par lecture.** Dans `sh7095.inc` de Saturnus,
`BEGIN_OP` exécute `DoIDIF()` avant le corps : `FetchIF` fait `timestamp++`
puis le corps lit à `timestamp` déjà avancé, et `MemReadRT` pose
`MA_until = max(MA_until, timestamp + 1)` — soit `timestamp_instruction + 2`
depuis le début de l'instruction. Notre `cache_read` en hit pose
`MA_until = cpu_now + 1` ; l'attente est de plus escamotée quand la parité
`FetchIF` (`PC & 2`) tombe sur l'instruction suivante. D'où le cycle manquant
sur les quatre lectures, cumulé sur ~500 trames de décompression → 34 trames
d'avance sur le fade blanc.

**Essai et limites.** Passer le hit de cache à `cpu_now + 2` globalement a été
testé puis retiré : le rejeu ne dépasse plus le début de scène (plus aucune
trace de boucle à la trame 1700 ; même comportement que l'essai antérieur qui
cassait le diary). Le correctif ne peut donc pas être un +1 global sur les
hits de cache : il faut reproduire l'ordre complet fetch/body de Saturnus
(`DoIDIF` avant le corps, `timestamp` avancé, `MA_until` en conséquence) ou
cibler la sémantique exacte des lectures haute WRAM en cache sans perturber
les boucles d'attente du boot. État de l'arbre restauré avant ce retrait ;
le seul correctif conservé du jour est celui du watch `fbwatch.c` (commit
`2256e6a1`).

## 16 décembre 2026 — refonte du cœur (DeepSeek) : relecture

Commits m0boy du 16/12 : `fa33d58` (SH7604 : données de cache et fenêtres
directes, `MA_until` lecture/écriture, verrous d'interruption SCU, ordre
DLYIDIF), `58dd880` (CD : horloge CDB, HIRQ différés, cadence CD-DA, fin de
lecture), `7240db5` (VDP1 mélange et coût, rapports de traitement, échange
conditionné au VBlank), `d8cb10e` (écriture atomique des sauvegardes sous
Windows). Côté deepeel : `2e832ffb` (rapport générique de blocage VDP).

Résultat annoncé par la session : NiGHTS 3810M synchrone jusque vers la trame
8000. Dernier watch de cette session : « candidate stopped at frame 7852
(status 0) ».

### Vérifié le 16/12 (build `build-nolto`, `DP_SAT_COMPAT=none`)

La compilation passe. `ctest -R 'saturn|sh2'` : **9 échecs sur 28**.

| test | symptôme |
|---|---|
| `saturn_sound_byte_0`, `_1` | 49 cycles, 25 attendus |
| `saturn_hblank` | cycles de scrutation VDP2 |
| `saturn_native` | « load interlock timing at step 0 » |
| `saturn_slave` | `test_saturn_slave.c:62`, `cycles == 3` |
| `saturn_bus` | coûts de lecture, ligne, écriture, SCSP, VDP1/VDP2 |
| `saturn_cd`, `saturn_mode2` | HIRQ `$0080` et état du drive (`test_saturn_cd.c:116,119,153`) |
| `sh2_timing` | profil 0 : `MUL.L`, `DMULS/DMULU`, `MAC` |

Une partie peut venir d'un changement voulu (HIRQ différés), mais ni le code
ni les tests n'ont été réconciliés ; aucun build antérieur n'a été rejoué pour
dater chaque échec.

### Réserves sur le code

1. **Le profil matériel suit Saturnus** dans `sh2.c` : suppression des cycles
   supplémentaires de `MUL.L` / `DMULS` / `DMULU`, `MAC` et `RMW GBR` de
   Saturnus, interlock de chargement non facturé (tous profils), fetch hors
   modèle de cache, parité `FetchIF`, pipeline multiplicateur `mm_until`.
   Côté CD, horloge CDB et HIRQ différés sont aussi repris de Saturnus sans
   garde (le seek de référence, lui, reste sur demande). Ces comportements
   sont à mettre sous profil ou à justifier par la documentation matérielle.
2. **Patch `saturnus` cassé** : le second bloc de
   `cmake/m0boy-saturnus-tas-compat.patch` est rejeté.
3. **Diagnostics dans le chemin chaud** : `getenv`
   (`DEEPEEL_SAT_CACHEDIRECTDBG`) à chaque accès au tableau de données du
   cache, que NiGHTS utilise comme RAM de travail ; `DEEPEEL_SAT_SNDTRACE`
   avec trame et adresses en dur.
4. **Format d'état** : `SaturnState` a grossi (données de cache,
   `write_finish`, `mm_until`, verrous SCU, champs CD) ; la compatibilité des
   save states et DSY existants n'a pas été vérifiée.
5. **Disque** : un watch sans `DEEPEEL_SAT_NO_DSY=1` écrit un DSY de référence
   de plusieurs Go (7,5 Go le 16/12).

### Watch sur le film intégral

Depuis `output/nights` :

```sh
env SDL_AUDIODRIVER=dummy TMPDIR=/run/media/m/Windows/deepeel-data/nights-watch \
  DEEPEEL_TASDB=$PWD/../../build/tasdb ../../build-nolto/deepeel desync run \
  --watch --platform saturn --rom "$PWD/IMAGE.cue" \
  --movie ../../build/tasdb/movies/2080/3810M/nye-nightsintrodreams-alllevels.bk2 \
  --bios BIOS.bin --reference-producer "$PWD/satref"
```

### Capture de référence par le tube commun (0.596.0)

Le point « Disque » ci-dessus est caduc : le watch lance le producteur sous
`desync ingest`, qui écrit un DSY3 compressé et incrémental. `satref` se compile
avec `output/nights/compile-satref.sh`. La capture brute de 7,5 Go du watch
précédent, repaquetée par `desync pack`, occupe 100 Mo (trames 1 à 7854 ; le
dernier enregistrement, interrompu, est perdu).

Comparaison Saturnus / m0boy sur les trames 1 à 1500, six domaines :

- trame 1 : `wram`, `lram`, `vram`, `cram` et `sound` identiques ; `vdp1` diffère
  par le motif de mise sous tension de Saturnus (le candidat met la VRAM à zéro) ;
- premier écart hors ce motif : `wram` trame 44 (80 octets), puis `sound` 52,
  `vram` 68, `cram` 70, `vdp1` 73, `lram` 623 ;
- trame 1500 : `lram`, `vram`, `cram` identiques ; `wram` 4435 octets, `sound`
  33004, `vdp1` 45403, motif de mise sous tension compris. Des plages de `vdp1`
  autour de `0xC000` diffèrent hors de ce motif : à examiner pour les défauts
  de textures du sol.

Non comparés : registres SH-2, VDP1/VDP2 et SCU, que `satref` n'envoie pas.
Le candidat ne déclare que des évènements IRQ (pas de DMA ni de banque).

### Herbe du sol : ligne de cache périmée (0.596.1)

Tirets crème sur l'herbe à la trame 2181, identiques en rendu logiciel et Vulkan.
La cause est en amont du VDP1 : à la trame 1962 du film, le décompresseur
(`$06007000`, sortie directe en VRAM VDP1) relit `05c68b3f` et obtient `e0`,
ancien contenu de l'adresse, au lieu du `dd` qu'il venait d'y écrire. m0boy ne
mettait à jour la ligne de cache du SH-2 que pour les écritures en work RAM ; le
SH7604 le fait pour toute écriture à travers une adresse cachée. L'erreur se
propageait ensuite de copie arrière en copie arrière.

| VRAM VDP1 `0x60000–0x7cf00`, trame 2000, contre Saturnus | avant | après |
|---|---:|---:|
| octets différents | 1894 | 0 |

Méthode : `desync --domain vdp1` pour dater l'écart, `DEEPEEL_SAT_WATCHW` sur
l'octet de sortie puis sur les variables du décompresseur. Test : `saturn_cache`.

### VDP1 : High Speed Shrink (0.596.2)

m0boy ignorait PMOD bit 12. Il est maintenant rendu par le CPU et par
`vdp1.comp` (manuel VDP1, `DrawLine` de Saturnus). À la trame 2181, les deux
rendus sont identiques. Reste ouvert : hors HSS, les end codes des texels sautés
par la réduction ne sont pas comptés (Saturnus les lit tous).

## 16 décembre 2026 — le résultat dépendait du découpage des ticks (0.596.3)

Une sonde de diagnostic (`DEEPEEL_SAT_WATCHW`, etc.) coupe les chemins rapides ;
le comportement émulé changeait alors, et les conclusions tirées des sondes
étaient faussées. Trois échéances manquaient au calcul du lot
(`cycles_to_event`) : le DMAC SH-2, le DSP SCU et la marche VDP1 (IRQ de fin de
tracé livrée 24 cycles trop tard à la trame 513). La marche VDP1 est désormais
un événement (`max(263, -crédit)` cycles après la précédente, comme Saturnus).

Vérifié sur NiGHTS : work RAM identique avec et sans sonde sur 11 500 trames.
Le candidat suit la référence jusqu'à la trame 8600 au moins (boss) ; il diverge
avant 8800 (le boss n'est pas touché). Divergence ouverte.

`ctest` : dix tests échouent (`native_chain`, `saturn_sound_byte_0/1`,
`saturn_hblank`, `saturn_native`, `saturn_slave`, `saturn_bus`, `saturn_cd`,
`saturn_mode2`, `sh2_timing`), à l'identique avec et sans ce correctif.

## 16 décembre 2026 — SF d'un INTBACK de statut et temps du 68000 son (0.596.4)

Correctifs dans m0boy (fidélité réelle, donc hors patch de compatibilité).

- **SMPC** : SF restait levé jusqu'à une phase vidéo fixe pour *tout* INTBACK. Le
  BIOS, au démarrage, émet un INTBACK de statut (`IREG0=01`) et attend SF : deux
  trames étaient perdues. Comme dans Saturnus (`smpc.cpp`), seul le relevé des
  manettes avec optimisation temporelle (`IREG1` bit 1 à 0) retarde SF.
- **68000 son** : le dépassement d'une tranche est reporté sur la suivante ; une
  lecture en RAM son coûte 2 cycles de plus (6 cycles en lecture, 4 en écriture,
  Saturnus) ; le décodeur de boucles d'attente ne facture plus ses propres
  lectures.

Observé sur NiGHTS (outil, pas matériel) : l'appui sur Start de la trame 706 est
pris en compte et le compteur de jeu du candidat suit la référence jusqu'à la
trame 8514 (écart de 0 ou 2 selon le point de capture). À la trame 8515 la
référence perd une trame de jeu et pas le candidat ; le boss n'est alors pas
touché et le niveau 2 n'est pas atteint. Divergence ouverte.

`ctest` : les mêmes dix échecs qu'en 0.596.3, aucun nouveau.

## 16 décembre 2026 — `Play` pendant une recherche : essai non retenu

Saturnus relance le délai de démarrage quand un `Play` au bit 7 (tête non
déplacée) arrive pendant une recherche ; m0boy garde la recherche en cours. Le
jeu le fait à la trame 708 (`1080 4ddf ff80 0113`).

- Appliquer la règle de Saturnus rapproche la WRAM des trames 712 à 920 (retard
  de phase de 2 ou 3 trames ramené à 1 ou 0), mais le film complet se dégrade :
  +5 trames vers 1500, puis partie différente à 7500 (compteur figé vers 8250),
  contre une divergence à 8514 sans elle. **Non retenue** ; à reprendre quand
  l'attente du jeu entre 1192 et 1299 (piste audio) sera expliquée.
- Traiter aussi la pause `11 FFFFFF` émise pendant la recherche bloque le
  chargement de la trame 1036. Non retenue.
- La divergence ouverte reste celle de 0.596.4. Pour la voir, comparer les
  *incréments* du compteur `060FFC0C` trame par trame : le jeu avance de 2 toutes
  les 2 trames, et un écart de compteur de 2 masque une trame perdue.

### Reprise du même jour : ce que l'essai `Play` corrige et ne corrige pas

Mesures sur 1 600 trames, essai appliqué puis retiré.

- Débuts de lecture CD : à une trame près jusqu'à la trame 1192 (sans
  l'essai, le candidat a jusqu'à deux trames d'avance dès la trame 752).
  Le `Play` répété de la trame 708 explique une des deux trames.
- Compteur de jeu `060ffc0c` : identique de 922 à 973 (sans l'essai, une
  trame d'avance une fois sur deux).
- Restent : des écarts d'une ou deux trames aux attentes de 1044 et 1196,
  puis la référence s'arrête de 1363 à 1375 et le candidat non (+5 sur le
  compteur à partir de 1376). La cause de cet arrêt n'est pas identifiée.

La correction reste hors du cœur tant que ce second écart n'est pas compris :
seule, elle donne un film complet moins bon.

## 16 décembre 2026 — lecture `INTBACK` optimisée en temps : essai non retenu

Cause établie d'un retard d'une trame sur chaque appui. Avec la lecture
optimisée (`IREG1` bit 1 à 0, celle de NiGHTS), Saturnus balaie les ports tard
dans la trame (relâche de SF à la phase 388 268) et publie alors le rapport et
l'interruption ; le cœur publie au mauvais moment. L'essai échantillonne et
publie à cette phase : sur 1 500 trames, les appuis vus par le jeu
(`060ffc4c`) tombent aux mêmes trames que la référence, sauf un relâchement ;
jusqu'à 8300 ils concordent à deux trames près.

Comparaison de la suite des états du jeu (octet `060ffc00`), qui est le bon
critère : le compteur `060ffc0c` seul reste proche alors que le jeu a déjà
pris un autre chemin.

| Variante | États concordants avec la référence |
|---|---|
| 0.596.4 (commitée) | jusqu'à 8513 ; l'état 13 attendu à 9784 manque |
| `INTBACK` seul | jusqu'à 1496 (candidat à 3706) |
| `INTBACK` + `Play` | jusqu'à 2011 ; le changement attendu à 8208 manque |

Aucune variante n'est donc meilleure sur le film entier : **non retenue**. Le
patch combiné est dans `output/nights/intback-play-trial.patch` (hors dépôt).
Ce qui reste à expliquer est la phase de la boucle de jeu à 30 images/s
(premiers écarts de compteur à la trame 974), liée au temps CPU et CD.

## NiGHTS 8514 : l'écart vient de la fin des chargements (2026-12-16)

Mesures sur la version committée (0.596.4), contre Saturnus. La boucle principale
change l'octet `060ffc6d` (compteur modulo 5) à chaque tour : sa période donne la
durée de chaque tour en trames.

- Jusqu'à 8514, les durées sont identiques sauf au démarrage et à trois
  chargements. De 2011 à 8208, tous les tours durent 2 trames des deux côtés.
- Chargements (début, durée) : référence 1036/258, 1495/518, 8207/308 ; candidat
  1037/258, 1496/516, 8208/306. Les deux derniers finissent donc **une trame trop
  tôt** (2012 au lieu de 2013, 8514 au lieu de 8515). Le jeu tourne ensuite en
  opposition de phase avec la référence, puis diverge au passage au boss.
- Le lecteur CD n'est pas en cause : sur les 14 `Play` entre les trames 1000 et
  2000, l'instant du premier et du dernier secteur après la commande concorde à
  environ 220 cycles près (`DEEPEEL_SAT_SECDELIV=1`, `REF_SECDELIV=1`).
- L'avance est prise par les commandes émises après la fin d'un `Play` : environ
  2 trames gagnées entre 1496 et 1960. Elle vient du temps côté SH-2.
- La boucle de décompression `060071fc`–`06007230` est exacte : mêmes
  histogrammes de cycles par tour des deux côtés (36 en régime courant, mêmes
  défauts de cache). Sur la fenêtre 1139–1146, aucune dérive nette.

La source précise des avances reste à trouver (copies des données CD, accès au
bus A/B et contention DMA sont les pistes non mesurées). Pour les horodatages,
comparer les intervalles entre commandes CD, pas des sommes par région : les
paires à délai groupées de la trace m0boy faussent les découpages fins.

## 16 décembre 2026 — arrêt du bus par DMA et temps des DMA du SCU DSP (0.597.0)

Deux coûts manquaient dans m0boy. Ils sont mesurés contre Saturnus et appliqués
directement au runtime.

- **DMA SCU depuis ou vers la WRAM haute** : les deux SH-2 sont arrêtés pendant
  le transfert (`bus_halt`), au coût par mot du bus visé. Un DMA de 368 644
  octets arrête 184 322 cycles (référence : environ 184 345).
- **DMA du SCU DSP** : chaque accès aux bus A et B occupe le DSP (13 cycles par
  mot vers la RAM son). Le BIOS attend le DSP (`PPAF` bit 16) environ 472 000
  cycles dans la référence, 14 000 auparavant dans m0boy.
- **`SF` d'un `INTBACK` optimisé en temps** : une commande émise après le balayage
  et avant le VBlank-IN suivant n'attend plus une trame entière.

Résultat sur le film NiGHTS (octet d'état `060ffc00`, référence disponible
jusqu'à 10997) :

| État | Référence | 0.597.0 |
|---|---:|---:|
| `00`, fin du deuxième chargement | 1496 | 1497 |
| `01` | 2011 | 2011 |
| `00`, troisième chargement | 8208 | 8209 |
| `01` | 8513 | 8515 |
| `0d` | 9784 | absent |
| `02` | 10163 | 10163 |
| `03` | 10340 | 10342 |
| `00` | 10834 | absent |

Le chargement de la trame 8207 dure 308 trames des deux côtés (306 avant) et la
rupture à 8513 a disparu. Restent `0d` et le dernier `00` : le candidat garde un
décalage d'une à deux trames (chargements démarrés à 1037, 1496 et 8208), donc
les entrées d'une seule trame du film ne tombent pas au même point de la boucle
de jeu. La signification des états n'est pas établie : l'arrivée au niveau 2
n'est pas vérifiée.

Les essais `Play` pendant recherche et `INTBACK` optimisé en temps, refaits sur
cette base, restent écartés : seuls, ils font diverger le film vers 3706 ;
ensemble, les chargements de 923 et 1036 deviennent exacts, mais celui de 1495
dure 516 trames au lieu de 518 et le troisième chargement n'arrive pas.

### Chargement de 1495 : où part l'avance

**Correction (16 décembre) :** la première analyse de cette section, fondée sur les journaux CD, était
fausse. La date `t=` des lignes `cdw` de la référence dérive d'environ 0,1 % par rapport à la trace
d'instructions : ni l'avance cumulée de 270 000 cycles ni un code de chargement « 0,11 % plus rapide » ne
sont établis. **Ne pas comparer des intervalles à partir de ces journaux** ; utiliser `REF_INSTR` /
`DEEPEEL_SAT_INSTR` filtrés sur un même point de code.

Mesures sur les traces d'instructions (observations de l'outil) :

- trames 1540 à 1549, 183 points de passage : écart final inférieur à 140 cycles ;
- appels isolés de `06006f62` (hors rafale) : le candidat est en avance de 46 000 à 51 000 cycles aux
  trames 1642 à 1650, d'environ 83 000 à la trame 1709, puis les rafales des trames 1715 à 1719 commencent
  avec 88 000 cycles d'avance. L'écart n'est donc pas né en 1721 ;
- trames 1715 à 1719 : les deux côtés traitent le même lot (331 et 332 appels), réparti différemment entre
  les trames ;
- la zone `060991cd-06099f0f` (2 986 octets, écrite par le CPU en `06007074`) diffère à la seule trame 1720 :
  c'est la même avance vue dans la WRAM.

**Piège de mesure :** apparier chaque passage au passage le plus proche borne l'écart à la moitié de leur
espacement. Sur un code qui repasse tous les 4 600 cycles, un « écart de ±2 000 cycles » ne prouve rien ;
apparier par rang, à partir d'un évènement isolé.

**Comparaison par rang (mesures de l'outil).** Le début de rafale de `06006f62` montre une avance qui croît
régulièrement : 6 000 cycles à la trame 1504, 68 000 à la trame 1634 (environ 500 par trame), remise à zéro
quand le jeu se resynchronise. Sur les trames 1554 à 1558 :

- à travail égal (k-ième itération de `06007110`, 504 itérations des deux côtés), les deux côtés restent à
  moins de 800 cycles sur 500 000, sans accumulation ;
- l'intervalle entre deux rafales diffère de 1 870 cycles : environ 1 000 pendant une interruption de la
  boucle, 864 dans la fin d'intervalle, où la référence paie un VBlank (818 cycles) dans la temporisation
  `0606c9e0` que le candidat a déjà terminée. Ce second terme est un effet de l'avance, pas sa cause ;
- durée de trame, phase du VBlank et coût par interruption : identiques à quelques dizaines de cycles.

La cause de la dérive n'est pas attribuée. Piste suivante : le même découpage sur les ~1 000 cycles de
l'interruption de la boucle, puis sur une dizaine d'intervalles pour voir si le terme se répète.

## 17 décembre 2026 — audit des anciens correctifs Saturn (0.598.0)

Vérification : séquence d'états NiGHTS identique sur 11 000 trames avant et
après chaque retrait (observations de l'outil).

| Ancien correctif | Verdict | Suite |
|---|---|---|
| `PADLATCH`, `INPUTONCE` (deepeel, adresses de NiGHTS en dur) | contournement | retiré |
| `PADLAG` (m0boy) | contournement | retiré |
| `SMPCEVENT`, `VBLANK_OFFSET`, `CD_SPEED`, surcharge `BBUS_*` | essais morts | retirés |
| constante `388268` de libération de `SF` | calibrage valable en 224 lignes NTSC 352 points seulement | remplacée par « VBlank-IN moins 5000 cycles SMPC » |
| manette verrouillée à la commande `INTBACK` (`a97e05c`) | **compensatoire** : Saturnus lit les ports pendant le balayage | conservée ; son retrait seul fait manquer le menu (`00` à 3706) |
| patch `saturnus` (`DP_SAT_COMPAT=saturnus`) | **périmé** : calé sur l'ancien cœur | réparé pour compiler, mais démarrage en retard de 173 trames ; à ne pas utiliser |
| HBlank sur les seules lignes visibles (`SATURN_HBLANK_EVERY_LINE=0`) | à vérifier : Saturnus la lève sur toutes les lignes | inchangé |

Restent hors de cet audit : la cadence et le seek du CD, et les coûts SH-2 du
profil matériel repris de Saturnus sans documentation matérielle (voir les
réserves du 16/12). Les 9 tests Saturn/SH-2 en échec le 16/12 le sont toujours.

## 17 décembre 2026 — fin de lecture CD et lecture de la manette au scan (0.599.0)

Méthode : comparaison de la suite des commandes CD (trame d'émission) entre Saturnus et le noyau, puis, au premier
écart, des lectures de registres CD et des traces d'instructions.

Premier écart : au boot, entre `Abort File` (`7500`) et `Init CD` (`0401`), la référence met 0,6 trame et le noyau
2 trames. Causes, corrigées dans m0boy (`saturn_cd.c`) :

- `Abort File` annule une fin de lecture pas encore publiée (Saturnus : `PlayEndIRQType` remis à zéro, plage de
  lecture derrière la tête) : le lecteur passe en PAUSE au secteur suivant, sans `PEND` ni les deux rapports « BUSY ».
- Le passage en PAUSE d'une fin de lecture a lieu dans un rapport périodique (bit `0x20` du CR1), qui relance la
  période. Le BIOS attend ce bit.

Ces deux corrections avancent le boot et révèlent que la lecture de la manette à l'émission de la commande
(`a97e05c`) compensait ce retard : le film décrochait au menu. Elle est remplacée par le comportement de Saturnus
(`saturn_devices.c`) : en lecture « time-optimised », ports lus au scan, en fin de trame, et rapport, IRQ et SF
publiés à cet instant.

Observations de l'outil sur 11000 trames, sans aucun décalage artificiel des entrées (référence entre parenthèses) :
`00@1496` (1496), `01@2010` (2011), `00@8208` (8208), `01@8514` (8513), `02@10162` (10163), `03@10341` (10340).
Restent : le chargement de la trame 1495 (516 trames contre 518) et `00@10834`, non atteint.

Audit perf du code relu : `cd_advance_events` décompte une dizaine d'échéances une à une ; une échéance absolue
unique la remplacerait (à faire avec les autres périphériques). La sonde `DEEPEEL_SAT_CDRR` coûte un test par
lecture de registre CD.

## 18 décembre 2026 — SF d'INTBACK, verrou SCU de Saturnus, cartouche de sauvegarde, horloge secteur au repos

Observations de l'outil (RAM à zéro, pas des mesures de matériel) ; les correctifs de fidélité sont dans m0boy.

- **SMPC** : le SF d'un INTBACK reste occupé jusqu'à CONTINUE/BREAK ou l'entrée en VBlank (`saturn_devices.c`).
- **SCU** : Saturnus recalcule un *verrou* de source (`RecalcMasterIntOut`), alors que le matériel et Ymir n'ont qu'un
  bit d'état. Le verrou est reproduit derrière `SAT_SCU_LATCH` ; la référence de fidélité reste le matériel.
- **Cartouche de sauvegarde 4 Mbit** (`DEEPEEL_SAT_CART=backup`) : la cartouche par défaut de Saturnus est une
  extension de sauvegarde (octet d'identification `0x21` en `0x04FFFFFF`, octets impairs = 512 Kio de RAM, en-tête
  « BackUpRam Format »). Sans cartouche, le bus A renvoie `0xFF` (fente vide, matériel). Avec elle, le jeu prend le
  même chemin que la référence (`06062d18`=1, `06062d1c`=0x400 à la trame 513) mais la séquence d'états ne change
  pas : ce n'est pas l'origine de l'avance de ~1 trame au démarrage.
- **Horloge secteur au repos** : le lecteur de Saturnus reste en phase PLAY après une pause (il relit le même
  secteur) ; chaque top de secteur (75264 horloges CD) relance le rapport périodique court (17712 horloges). Le
  rapport périodique n'est donc pas un simple 187065 plat. Sonde de référence : `REF_PERLOG=1`
  (`refper sector` / `refper report`, patch local de `cdb.cpp`). Le modèle est dans m0boy, **désactivé par défaut**
  (`DEEPEEL_SAT_SPIN=1`) : il ramène la chronologie des commandes du BIOS à la trame 224 à ~1 % de la référence
  (`0200` à 186,7k cycles pour ~189k attendus) et les états `03@667 10@680 11@707` à une trame de la référence,
  mais le premier `Play` de NiGHTS (trame ~706) attend alors la fin de la recherche, là où Saturnus quitte sa boucle
  de scrutation `5100` environ 62k ticks après la commande (sans rapport périodique entre-temps) ; la suite dérive
  (`02@1021` au lieu de `02@745`). La condition de sortie de cette boucle est à identifier avant d'activer le modèle.
- Le journal `SATURN_CD_LOG` affiche maintenant statut, FAD, secteurs restants, recherche et horloge au repos.
- Piste du `Play` de la trame ~706 (relevé de la référence, `REF_INSTR`, `REF_IRQTRACE`) : après `1080`, Saturnus
  exécute 10 itérations de la boucle principale du jeu (34 commandes `5100` de statut, tous les statuts renvoient
  BUSY/FAD cible) et envoie `3000` ~62k ticks plus tard ; un VBlank-IN tombe 31k ticks après `Play`, la sortie
  ~31k ticks après ce VBlank, **sans rapport périodique entre-temps** (le suivant est une trame plus tard). m0boy
  (sans le modèle) sort ~57k cycles après son VBlank, 85k cycles après `Play` ; avec le modèle, aucune sortie avant
  la fin de la recherche. Le prochain relevé utile est la valeur testée par la boucle (mémoire du jeu autour de
  `06070c68`/`06070ca4`, fonction `0606fcee` = envoi de commande + attente CMOK) comparée entre les deux côtés.


### Trame 706, suite : le chemin diverge au retour de `0x0606a4b4`

Avec `DEEPEEL_SAT_SPIN=1`, les registres CD lus par le jeu (HIRQ, CR1-CR4) sont identiques à Saturnus (± 40 cycles) jusqu'au 10ᵉ `5100`, puis le jeu de Saturnus envoie `3000` (`0x0606f518`, drapeau `obj+0x304` posé par `0x0606dee6` qui teste `obj+0x38 == r5`, `obj = *0x06070c9c`) alors que m0boy renvoie `5100`. Le chemin d'exécution est le même jusqu'à `0x0606a4b4` (retour d'une fonction d'état), puis Saturnus poursuit en `0x0607008e` (gestionnaire de flux CD, `0x0606cc46`, `0x0606c3f8`) et m0boy en `0x060bf894` (code `0x060b…/0x060c…` du jeu) : même fonction, appelant différent. La divergence ne vient donc pas du lecteur mais de l'ordonnancement des tâches du jeu (quelle tâche tourne au moment du VBlank), à comparer par la pile (`r15`/PR) à l'entrée de `0x0606a4a4`.


### NiGHTS 8216-8290 : journaux de commandes CD comparés (2026-12-18)

Journaux `refcd.log` (Saturnus) et `candcd.log` (candidat, trame +1 pour l'appariement), commandes hors sondage `51xx`/`0000`, de la trame 8200 à 8700 :

- la **suite des commandes est identique** (4401, 4200, 4603, 4800, 5000, 3000, 1080, puis cycles 5200/5300/6100/0600/6200) jusqu'au 153e élément ; la première divergence de suite est à la trame 8287 (référence `5000`, candidat `5200`) ;
- la **dérive de temps** entre les deux croît presque linéairement : +15 600 cycles à la première commande (8216), +50 000 vers 8240, +110 000 vers 8284 — le candidat émet ses commandes de plus en plus tôt dans la trame (~1 400 cycles par cycle de commande 5200…6200) ;
- ce n'est donc pas un ordre de commandes qui diffère mais un **débit** : le chargement du candidat avance plus vite que celui de Saturnus (cohérent avec « les chargements finissent 2 trames trop tôt » et avec l'horloge de secteur `PeriodicIdleCounter`/`DriveCounter` à 44100·256/150 de Saturnus). Piste suivante : comparer la durée entre deux `6200` successifs et les périodes de secteur (`refper sector`, `REF_PERLOG`) côté Saturnus avec le candidat, pour isoler la constante qui manque ~1 400 cycles par cycle de lecture.

### Profil du cœur Saturn et première optimisation (2026-12-18)

`perf` sur NiGHTS, 2000 trames : `step_inner` 46,7 %, `saturn_step_branch` 9,3 %, `cache_read` 8,5 %, `sequential` 7,4 %, `fetch` 6,7 %, `read_bus` 3,8 %, `advance_frame` 2,8 %. L'interpréteur SH-2 domine : le vrai gain restant est la recompilation par blocs. Audit rapide de `fetch` (m0boy sh2.c) : chemin rapide WRAM sans observateur (une lecture 16 bits, pas d'appel `observed`) ; banc 3000 trames 29,9 → 29,4 s, empreinte WRAM inchangée (`3a93a614…`).

Dérive CD 8216-8290 : les intervalles entre commandes `5200` sont proches (candidat 0,5 à 1 % plus court, p. ex. 1 134 336 contre 1 124 180), donc la cadence secteur (190 909 cycles) n'est pas en cause ; c'est le coût SH-2 du code de chargement qui est légèrement trop faible.

### Disques CHD natifs (2026-12-18)

`deepeel saturn explore disque.chd` lit directement un CHD CD-ROM : m0boy embarque libchdr (BSD-3, avec lzma/miniz/zstd, `targets/saturn/runtime/libchdr`) ; `saturn_chd.c` décode une fois le CHD en BIN par piste + CUE dans un cache (`$M0BOY_CD_CACHE`, sinon `$XDG_CACHE_HOME/m0boy/cd`, sinon `~/.cache/m0boy/cd`), marqué par taille+date du CHD, puis ouvre ce CUE comme n'importe quel dump. Vérifié sur Sega Rally (Europe) : capture de la trame 2364 octet pour octet identique à celle du chemin `chd2cue` + CUE. L'outil `tools/chd2cue.c` reste utile en dehors de deepeel.

### Rally trame 1890 : le reste est la poussière (2026-12-18)

Après la correction des arêtes, les 1570 pixels d'écart de la trame 1890 (candidat) contre 1889 (Saturnus) se concentrent dans la zone x 200-330, y 110-200 : le nuage de poussière derrière la voiture. Les sprites y sont les mêmes mais leurs positions diffèrent d'un motif à l'autre (état pseudo-aléatoire ou phase de l'animation du jeu), pas de bord ni de texture mal dessinés. C'est une différence d'état de jeu, pas un défaut de rastérisation VDP1.

### NiGHTS 8220 : la boucle `06007200` n'est plus en cause (2026-12-18)

Sondes d'instructions des deux côtés (`DEEPEEL_SAT_INSTR=8220:06007200:06007230`, `REF_INSTR*`, journal de la référence dans `watch_saturn.log` du TMPDIR) : la boucle de copie rapide domine le maître (histogramme `DEEPEEL_SAT_HISTF` : `06007200/220` ~33 000 tours-instructions par tranche) et sa période est **88 cycles dans les deux** (référence 5 152 tours sur 88, candidat 3 956 sur 88), avec le même coût par instruction (`0600720c` 8, `06007210` 49 ; `06007200` 2 ; etc.). Les anciens écarts de 1 cycle par lecture (trame 1700) sont donc résolus par la refonte du 16/12. La dérive de ~1 % des intervalles de commandes CD vers 8216-8290 vient d'ailleurs : prochaines pistes, le chemin des interruptions entre les boucles (`0601f090`, `0601f140`…, maître et esclave) et les DMA SCU/VDP1 de cette phase.

### Rally attract depuis le CHD (2026-12-18)

`desync run --watch` sur le CUE décodé depuis le `.chd` (cache `M0BOY_CD_CACHE`), 3200 trames, `--diverge-pct 2`, avec le correctif des arêtes VDP1 : aucune divergence d'écran supérieure à 2 % n'est signalée et aucun enregistrement du flightrec n'est produit. Réserve : le détecteur de divergence d'écran n'a jamais été validé sur un écart connu en mode attract ; il reste à le tester sur une régression volontaire avant de s'en servir comme preuve.

## Détecteur d'écart d'écran en watch Saturn

Constat (2026-12-18) : la boucle `--dsy-window` de `deepeel saturn` n'appelait pas l'enregistreur de vol, donc un
watch Saturn n'a jamais comparé les écrans ni écrit de bundle `FLIGHT-DUMP` — l'absence de rapport « > 2 % » sur
l'attract Rally ne prouvait rien. Branché maintenant sur le même `dp_flight_on_frame` que les autres plateformes
(seuil `--diverge-pct`/`DEEPEEL_DIVERGE_PCT`, défaut 5 %, bundles dans `DEEPEEL_FLIGHT_DIR`), avec l'appariement
candidat N ↔ référence N-1. Validé sur Rally (2000 trames, seuil 1 %) : il remonte des écarts réels (trames ≈ 244, 782,
1059-1075 fondu du logo SEGA SPORTS à phase décalée, 1202, 1284, 1406, 1496, 1762), à analyser un par un.

### Écarts remontés par le détecteur sur l'attract Rally (0-2000)

- **Fondus du logo SEGA SPORTS (trames 782, 1059-1073 impaires)** : jusqu'à 100 % de pixels différents (fond gris contre
  noir), alors que l'image se rejoint à la trame suivante. Sonde `DEEPEEL_SAT_V2W=0x114:0x11f` (m0boy, écritures des
  registres de décalage de couleur VDP2 avec la position du faisceau) : le jeu écrit COAR/COAG/COAB aux lignes 7-17 de
  l'affichage (`v2w f=1061 reg=115 val=40 vcnt=7`). m0boy applique les registres à toute la trame (rendu en fin de trame) ;
  Saturnus ne montre l'écriture qu'à la trame suivante ; le matériel l'applique ligne par ligne (haut de trame ancien,
  reste nouveau). deepeel est donc plus proche du matériel que Saturnus sur ce point ; non corrigé (ce serait un latch
  par trame propre à Saturnus, à placer dans le patch de compatibilité si la synchro bit à bit des fondus devient utile).
- **Trames < 300 (ex. 244)** : l'image de référence est en 330 px de large (transition de résolution) contre 320 chez
  nous ; le comparateur rééchantillonne, d'où des arêtes différentes : artefact de comparaison, pas de rasterisation.
- À examiner : 1202, 1284, 1406, 1496, 1762 (5-17 %).

### Comparateur d'écrans : recadrage et appariement (2026-12-18)

- Tailles différentes : la référence Saturnus est entourée d'une bordure (352×240 autour de 352×224, 330×256 autour de
  320×224) ; le comparateur rééchantillonnait, d'où 60-90 % d'écarts fantômes sur NiGHTS. Il compare maintenant la zone
  commune centrée (`dp_flight_compare_screens`), le rééchantillonnage ne servant plus qu'aux géométries vraiment
  différentes (haute résolution ×2). Avec ce recadrage, le décalage vertical optimal mesuré est exactement 8 lignes.
- Appariement : le décalage candidat/référence n'est pas constant (NiGHTS : N↔N-1 avant 1500, N↔N ensuite). Quand
  l'appariement courant dépasse le seuil, le détecteur essaie les trames voisines (±1), garde la meilleure et signale
  `frame pairing with the reference shifted by …` ; seul l'écart d'image résiduel est une divergence.
- NiGHTS, 6500 trames, seuil 3 % : 7 écarts seulement (361 logo BIOS non rejoué par le HLE, 495 9 %, 1013 18,6 %, 1569,
  2036, 2290, 4759), le reste du film sous 3 %.
- Coût VDP1 des lignes (m0boy `saturn_vdp.c`, d'après Saturnus `vdp1_common.h` `DrawLine`) : une ligne pré-clippée coûte
  4 cycles (et s'arrête là), 12 sinon (8 avec PCD, qui saute le pré-clip), plus un cycle par pixel parcouru ; la ligne
  s'arrête au premier pixel hors cadre après en avoir dessiné un. L'ancien modèle facturait 12 + tous les pixels même
  hors écran (PCD : 4, à l'envers). Effet sur Rally : la voiture manquante à la trame 1284 (liste VDP1 qui débordait de
  deux trames) est corrigée ; total d'écart d'écran 0-2000 : 2377 → 2353.

### NiGHTS : détecteur sur 9800 trames (2026-12-18)

Seuil 3 %, film intégral `nye-nightsintrodreams-alllevels` : 9 écarts seulement (361 logo BIOS, 495, 1013 fondu du
titre, 1569, 2034, 2376, 4754, 7858 6,6 %, 8525 7,8 % MAE 1,46). Aucun écart d'image soutenu après 4754 : le chargement
du niveau 2 (divergence de cadence CD à 8287 dans le journal) et le boss (~8800) ne produisent pas de divergence
d'écran. 7858 et 8525 sont des décalages d'une trame d'un fondu blanc (fin de boss) et d'une barre de score, pas une
désynchronisation du jeu. Les chiffres sont des observations de l'outil.

### NiGHTS : film intégral rejoué (2026-12-18)

`nye-nightsintrodreams-alllevels` (69 997 trames, BizHawk 2.2.1) rejoué en entier en watch contre Saturnus, seuil
5 % : 18 trames isolées au-dessus (361, 495, 998, 1569, 2034, 2290, 4759, 7906, 8525, 10406, 21037, 21505, 30509,
39304, 39785, 48622, 49103, 59662), toutes des fondus, transitions de résolution ou décalages d'une trame ; aucune
divergence soutenue jusqu'à la dernière trame. Le décalage d'appariement candidat/référence passe de -1 à 0 vers 140
et à +1 vers 21304. Observation de l'outil sur cette machine, pas une mesure de matériel.

### Profil du core Saturn (2026-12-18)

`perf record` sur NiGHTS, 2500 trames (`build-nolto`, compat none) : `step_inner` 46,6 %, `saturn_step_branch` 9,4 %,
`cache_read` 8,9 %, `sequential` 7,2 %, `fetch` 6,6 %, `read_bus` 3,9 % ; tout le reste sous 2,3 %. L'interpréteur
SH-2 pèse environ 80 % ; le chemin chaud (fetch WRAM direct, cache à 4 voies) est déjà mis à plat, un gain
significatif demande la recompilation par blocs (traduction des blocs de base avec cache d'instructions décodées), pas
des micro-réglages. Banc `tools/saturn_bench.sh`, 3000 trames : 29,4 s en `build-nolto` (≈100 trames/s), 27,3 s avec le
build LTO (profil de compat Saturnus, empreinte différente : pas comparable à l'identique). PGO : `M0BOY_PGO=generate`
puis `use` dans un arbre dédié, non fait.

### Registres VDP2 par ligne : essai négatif sur Rally (2026-12-18)

Les écarts de ciel à 1332, 1486 et 1098 viennent d'écritures de défilement NBG (`$70-$9F`) faites aux lignes 25-35 de
l'image, une trame sur deux. Essai : journal des écritures de registres pendant l'affichage (ligne, registre, ancienne
valeur) et relecture par ligne, dans le shader Vulkan (le rendu que le watch compare ; `saturn_render` n'est que le
repli logiciel) et dans le rendu logiciel, avec un délai de latch réglable. Comparaison trame par trame sur les trames
communes (les écarts par trame sont reproductibles, seul l'ensemble des trames notées varie d'un lancement à l'autre) :
délai 0 : 9 trames pires / 2 meilleures ; 30 : 4 / 2 ; 60 : 7 / 2 ; très grand (registres de la trame précédente) :
aucun effet. Aucun réglage n'améliore la référence : le décalage ne vient pas d'un simple latch par ligne côté
Saturnus. Essai retiré (pas de code mort) ; piste suivante : l'ordre exact entre l'écriture de défilement et le
moment où Saturnus lit les registres de la ligne (lecture avancée du VDP2), à mesurer sur les sources de
`vdp2_render.cpp` avant tout nouveau code.

## Sega Rally Championship (Europe) : démarrage

- **Format** : le disque est un CHD ; deepeel ne lit pas (encore) le CHD, il faut le convertir en BIN/CUE.
- **Premier démarrage du BIOS** : sans NVRAM, le BIOS affiche « Set Language / Set Clock ». Saturnus règle l'horloge et la
  langue (RTC de l'en-tête des masques) et lance le jeu directement. Côté deepeel, `DEEPEEL_SAT_RTC="AAAA-MM-JJThh:mm:ss[,LANGUE]"`
  fait pareil pour une capture sans film (`--dsy-boot`), et `DEEPEEL_BOOT_PAD="PREM-DER:MASQUEHEX,…"` injecte un script de
  manette (masque Saturn brut) pendant cette capture.
- **Code région SMPC** : il vient maintenant de l'en-tête du disque (premier symbole de zone à +0x40 : J=1, T=2, U=4, B=5,
  K=6, A=0xA, E=0xC, L=0xD), `DEEPEEL_SAT_AREA` (hexa) le force. Avant : 4 en dur, donc « Game disc unsuitable for this
  system » pour un disque européen.
- **Seek (CD `0x11`)** : la cible (FAD, ou piste/index) devient la position du capteur. Avant, le FAD restait à l'ancienne
  valeur ; le BIOS, qui fait un Seek vers la piste 2 juste avant de lancer le jeu, voyait un état faux et se réinitialisait
  (`0400`, retour au menu CD). Avec le correctif Rally arrive au logo SEGA Sports puis à l'écran titre (trame ~1500).
  Empreinte NiGHTS (1500 trames) inchangée par ce correctif.
- **BCR1.MASTER en lecture seule (cause des polygones déchirés)** : le BIOS écrit BCR1 sur les deux CPU ; l'écriture brute
  effaçait le bit 15 (MASTER) de l'esclave, qui se croyait alors maître. Rally choisit son contexte par CPU d'après ce bit
  (`mov.w @($FFFFFFE2),r0 ; cmp/pl`) : maître `$060D14A0`, esclave `$060D1CA0`. Les deux CPU partageaient donc le contexte
  `$060D1400` (matrice en `$060D1620` écrasée en alternance) → profondeur nulle, ~10 divisions par zéro par trame, décor
  en éclats. Le bit est maintenant conservé par CPU (`sh2.c`, écriture `$FFFFFFE0-E3`). Écran titre : décor, route et
  voiture comme Saturnus (comparé aux PPM de référence). Empreinte NiGHTS (1500 trames) inchangée.
- **Autres correctifs de fidélité** (m0boy 99ada8d) : DIVU (débordement 32/32 et 64/32, miroir `$20-3F`), saturation de
  MAC.L/MAC.W (suivant Mednafen), lecture bus de TAS.B. Ils n'étaient pas la cause du décor mais restent justes.
  `test_sh2_timing` échoue déjà avant ces changements (DMULU.L/MAC.L/MAC.W : cycles en plus), à traiter à part.
- **Pièges d'outillage** : la sonde `wwatch` imprimait les registres du mauvais CPU quand l'esclave tournait (le contexte
  courant est toujours `state.cpu`, `state.slave` contient l'autre) : ce qui avait fait croire à une pile partagée.
  Nouveaux : `DEEPEEL_SAT_WATCHSTACK=1`, `DEEPEEL_SAT_DIVDBG=1`, `SATREF_RAMDIR/RAMFROM/RAMTO/RAMSTEP` (dumps bruts des
  domaines côté Saturnus). Audit perf : un test de drapeau statique en plus dans `read_bus`, négligeable.
- **Timing PAL (m0boy 7228836)** : le retard de ~400 trames venait du code zone E : Saturnus passe en PAL (`ss.cpp`, zones A/C/D : 313 lignes, 50 Hz, VBlank PAL de `VTimings`, TVSTAT bit 0) alors que m0boy restait en 263 lignes NTSC ; la boucle de délai du BIOS (`0x1d3c`, 3,6 M itérations, 133 651 par trame de référence contre 112 301) durait donc 20 % de trames de plus. Après le correctif : fin de boucle f37, phases BIOS (`DEEPEEL_SAT_HIST_EACH=1`, `DEEPEEL_SAT_HIST_ROM=1` pour compter aussi les PC en ROM BIOS) identiques à la référence jusqu'à la logo-prep (f69), premier lot CD f36/37, grand lot f366, démarrage esclave f586/587. NiGHTS (zone U) inchangé (md5 `ca419ed7…`).
- Avec `DEEPEEL_SAT_CD_SEEK=saturnus` les `Play` suivent la référence à 1-3 trames près (587, 589, 594, 597, 661, 673, 758, 795…) ; avec le modèle matériel par défaut le candidat les enchaîne jusqu'à 11 trames plus tôt à f784 : pour une comparaison Saturnus sans film, utiliser ce réglage.
- **CHD** : `tools/chd2cue.c` extrait un CHD en `.bin` par piste + `.cue` (libchdr ; le source et les bibliothèques sont dans `oracles/ymir/vendor/libchdr`, compiler avec `cc -O2 tools/chd2cue.c -I…/libchdr/include … libchdr-static.a libchdr-lzma.a libminiz.a libzstd.a -lm`). Sur le CHD de Rally, la piste 1 est identique octet pour octet à celle de `rally.bin` ; les pistes audio sont ré-échangées en little-endian et leur pré-intervalle (VAUDIO, 150 trames) devient `INDEX 00`/`INDEX 01 00:02:00`. La lecture native dans deepeel reste à faire (vendoriser libchdr).
- **Watch sans film (attract)** : `deepeel desync run --watch --platform saturn --rom DISQUE.cue --bios BIOS --reference-producer ./satref --frames 3200` avec `DEEPEEL_SAT_MASKS=fichier.masks` (en-tête RTC, entrées neutres), `DEEPEEL_SAT_RTC` et `DEEPEEL_SAT_CD_SEEK=saturnus` dans l'environnement. Sans `--movie`, le candidat ne reçoit pas `--tas` et la référence lit le même fichier de masques.
- Attract f1100-3200 comparé image par image à Saturnus (planches candidat|référence, step 100) : aucun défaut graphique visible (classements « Championship Top 16 », voitures, ciel, sable) ; les écarts de pixels (13-55 k sur 90 k à f2000+) sont des plans de démo décalés de quelques trames. À f1404-1407 la VRAM VDP1 ne diffère que de 84-98 octets (table de commandes écrite un peu plus tôt/tard + quelques entrées gouraud à 0x66xx), les 572 commandes et leurs coûts sont identiques : reste un décalage de phase CPU/trame, pas un bug de rastérisation.
- **Ombre sous la voiture et traits d'un pixel (m0boy, `saturn_vdp.c`)** : sur les trames d'affichage 1890, 2364 et 2698 du watch, des diagonales d'un pixel apparaissaient le long des arêtes des polygones noirs de l'ombre. Les images candidat N et référence N-1 sont les paires à comparer (le candidat affiche une trame plus tard). Cause : `v1_quad` calculait les extrémités de ligne par formule fermée (`v1_axis`) et l'éventuel pixel « anti-fissure » d'après une règle approchée ; le VDP1 (Saturnus `EdgeStepper` + `DrawLine<AA=true>`) marche par erreurs de Bresenham et, sur un pas diagonal, plotte aussi le pixel que le pas vient d'enjamber. Un port Python exact de Saturnus donnait précisément les 34 pixels manquants de l'arête incriminée (`17e0`, `xy=90,103 79,86 -21,103 0,121`), et la formule fermée divergeait sur environ la moitié des quadrilatères aléatoires. `v1_quad` marche maintenant les deux côtés (`V1Edge`, compteur de pas pour la rampe de Gouraud) puis chaque ligne en incrémental (pixel supplémentaire inclus) : plus exact et sans division par pixel. Écart d'images après correction : f2364 896 → 94 pixels, f2698 1704 → 1067, f1890 2104 → 1570 (le reste est le clignotement « Press Start » et le calage d'une trame). Empreinte du banc NiGHTS (3000 trames, WRAM) et durée inchangées. Sonde ajoutée : `DEEPEEL_SAT_V1PX="x,y;x,y"` liste les commandes qui écrivent ces pixels du tampon VDP1 (trame de départ de la liste et tampon inclus). Audit perf : un test `v1_probe_n` par pixel tracé, négligeable.
- Attract (f1100-1900) calé à ±1 trame de jeu ; reste du bruit au niveau du texel sur la route (≈2 700 pixels à f1405), une ligne en haut d'image et la voiture : à traquer (échantillonnage de texture VDP1/VDP2).

## Optimisation : `cache_read` (2026-12-18)

`cache_read` ne relit plus `getenv`/CCR à chaque accès : la purge et la trace CCR passent par un chemin lent
déclenché seulement par le bit de purge, et la comparaison validité+tag se fait en un test. Banc NiGHTS 3000 trames
(build-nolto) : 29,4 s → 28,3 s, empreinte DSY identique (md5 3a93a614…). Profil 2000 trames : `step_inner` 47,8 %,
`saturn_step_branch` 8,3 %, `sequential` 8,0 %, `cache_read` 7,2 % (8,9 % avant), `fetch` 7,0 %. Le reste est
l'interpréteur lui-même : un gain d'un autre ordre demande la recompilation par blocs (non commencée).

## PGO + LTO (2026-12-18)

`cmake -DROM=<cue> -DSATURN_TAS=<bk2> "-DCONFIGURE=-DDP_SAT_COMPAT=none;-DM0BOY_PREFER_CLANG=OFF" -DOUT=<dir> -P cmake/pgo.cmake`
(gcc, entraînement 2500 trames du film NiGHTS). Banc NiGHTS 3000 trames : 28,3 s (build-nolto) → 21,0 s, soit −26 %,
empreinte DSY identique (md5 3a93a614…). C'est le plus gros gain mesuré du core à ce jour ; la sortie va sur le
disque Windows (`/home` est presque plein). Les chiffres sont une observation de cette machine.

## Rally : pics d'une trame sur le ciel — cause trouvée (2026-12-18)

Cause : Saturnus présente l'image **à l'entrée en VBlank**, alors que notre capture lit l'état **après la fin de
trame**. Or les jeux écrivent dans le VBlank pour la trame suivante (ici l'octet `Mx` de la table de rotation RBG0,
`0x7ff45`, écrit à vcnt 273, juste après le VBlank-in) : notre image montrait ces écritures une trame trop tôt, d'où le
décalage d'environ 10 px du ciel pendant une seule trame. Éliminé avant de trouver : registres de défilement (constants),
latch ligne par ligne de la table (aucun effet), rendu logiciel vs Vulkan (mêmes écarts). Attention : dans les journaux
de diagnostic `vdp2_regs[8..9]` est HCNT, VCNT est `[10..11]`.

Correctif générique (m0boy `saturn.h` `view`, `saturn_display_begin/end`, rendu Vulkan) : au VBlank-in, instantané des
registres VDP2 et ouverture d'un journal d'annulation des écritures VRAM/CRAM (64 Ki entrées, invalidé si débordé) ;
au rendu, les écritures de VBlank sont annulées sur place puis rétablies. `DEEPEEL_SAT_NOVIEW=1` rétablit l'ancien
comportement (comparaison).

Mesures : Rally 1400 trames (seuil 5 %) : moyenne 0,226 → 0,077 %, 1332/1378/1386/1396/1398 disparus, 22 trames
meilleures, 0 pire (reste 581 8,3 %, 784 9,4 %, 1203 5,4 %). NiGHTS 2500 trames, seuil 2 % : 7 → 3 dumps (reste 361
écran noir, 495, 2054). L'empreinte DSY du banc (domaine wram) est inchangée.

### Rally 781-784 (fondu du logo SEGA SPORTS), état après la vue VBlank-in

`COAR/COAG/COAB` (`0x114-0x119`) sont réécrits toutes les 2 trames à vcnt 288, pc `0x06022ea4/ed0/efc` (valeurs
`0xff31, 61, 91, c1, f1`, soit −207, −159, −111…) ; l'arithmétique du décalage de couleur est identique à Saturnus
(`vdp2_render.cpp` 2606 : somme signée 9 bits + saturation). Écart croissant 781 2,9 % → 784 9,4 % : le fondu de la
référence retarde d'une trame, c'est donc l'instant de l'écriture du jeu (temps CPU), pas le rendu. La trame de
Saturnus se termine à `VTimings[TOP_BLANKING]-1` (`vdp2.cpp` IncVCounter) et ses lignes sont rendues à leur heure.
À explorer : comparer le journal d'écritures VDP2 de la référence (non fourni par `satref`) à celui de m0boy.

### Écarts restants Rally / NiGHTS : tous des transitions de temps de jeu (2026-12-18)

- **Rally 581** : le jeu écrit `TVMD` `0x0020` (affichage coupé) à vcnt 312 (dernière ligne PAL) de la trame 580 puis
  `0x0001` à la trame 583 ; la référence montre encore le logo en 581 (largeur 330), nous un écran noir : l'écriture
  tombe à ±1 ligne de la frontière de trame de Saturnus (`TOP_BLANKING-1`). Temps CPU du jeu, pas rendu.
- **Rally 1203** : particules de poussière à positions différentes (état jeu/aléa), rendu identique par ailleurs.
- **Rally 784** : voir ci-dessus (fondu décalé d'une trame).
- **NiGHTS 361** : logo animé du vrai BIOS côté référence, BIOS HLE chez nous (décision documentée, pas un bug de rendu).
- **Rendu VDP1 sur GPU (PC)** : déjà en place pour la fenêtre (`saturn_window.c` `draw_vdp1` → `saturn_vulkan_draw_vdp1`,
  `vdp1_gpu` ne parcourt que pour le temps) ; VDP2 passe par `vdp2.comp`.

## Rally : ombre sous la voiture et traits sur l'herbe (2026-12-18)

Observation (outil) : dans la fenêtre, l'ombre de la voiture (trames ~1800, ~2300) montrait des traits blancs fins le
long de ses bords, l'herbe (~2700) des traits verticaux ; les dumps `desync` (rendu CPU) n'avaient aucun écart de cette
forme. Cause : le rastériseur CPU de m0boy parcourt les polygones avec les marcheurs de Saturnus (`EdgeStepper` pour les
côtés, `DrawLine` avec le pixel anti-trou, commit m0boy `aa7c6b1`), mais `vdp1.comp` (chemin GPU de la fenêtre)
interpolait encore avec l'ancien arrondi entier : 69 polygones aléatoires sur 120 différaient du CPU.

Correctif (m0boy `9c8e2ce`) : formes fermées des deux marcheurs dans le shader (un thread = une ligne d'écran, la
position d'un pixel se calcule depuis son indice), vérifiées exhaustivement contre les marcheurs CPU (4 millions de cas)
et par une simulation C de l'ordre exact des pixels tracés par ligne (20 000 polygones, ordre identique). Le test
`test_saturn_vulkan` compare désormais 120 polygones/sprites déformés aléatoires (plats, Gouraud, texturés, retournés)
au framebuffer CPU : `VDP1_FUZZ=3000` en passe 3000 sans écart ; ses attentes périmées (voisin diagonal inversé :
(48,49) selon `DrawLine` AA) sont corrigées. Variables de diagnostic du test : `VDP1_DIFF_DUMP`, `VDP1_PPM`,
`VDP1_CASE`, `VDP1_OP`, `VDP1_FUZZ`. Non vérifié à l'écran faute de fenêtre dans la session : à confirmer sur les trames
1800/2300/2700.

Outils de watch ajoutés : `DEEPEEL_DUMP_AT="f1,f2"` force un dump (écrans ours/ref/diff) aux trames de référence
indiquées, même sous le seuil `--diverge-pct` ; `DEEPEEL_DIVERGE_RELATCH=1` redéclenche un dump par épisode ;
`DEEPEEL_WATCH_DIVERGE_FRAMES` règle le nombre de trames consécutives exigé (60 par défaut).

## Rally : dérive d'une trame de la boucle de jeu (en cours)

Observation (outil, pas matériel) : le jeu attend `0x06002d84` ≠ 1 (boucle `0x060023f0`, handler V-Blank-in qui l'écrit en `0x06002302`/`0x060023ea`). Côté ours le handler passe aux trames 484-489, puis aucun passage aux trames 490-492 (le jeu est dans le BIOS, appel de lecture CD), reprise en 493. Côté Saturnus (étiquette décalée de +1) le handler est atteint aux trames 491 et 492 (une seule instruction tracée), reprise en 493-494. La durée de l'appel BIOS (HLE côté ours) diffère donc d'environ une trame : c'est la source probable de la dérive qui produit les écarts 581/784. Piste suivante : tracer l'appel BIOS en `0x002f04`/`0x003c12` des deux côtés et comparer le temps d'attente CD (HIRQ). Le journal d'annulation de la vue VBlank couvre désormais aussi les écritures mot/long (`note_write`, m0boy 376d0cc).

### Rally : DRDY de la commande 0x73 différé (fidélité CD)

Le journal `REF_CDRR` de Saturnus, comparé lecture par lecture à `DEEPEEL_SAT_CDRR`, montre que `Get File Info` (0x73) publie ses résultats puis attend 128 horloges du bloc CD avant de lever `DRDY` (`cdb.cpp`, `CMD_EAT_CLOCKS(128)`). m0boy levait `DRDY` en même temps que `CMOK` : le BIOS prenait une autre branche d'attente. Corrigé avec `delayed_hirq(s, 128, HIRQ_DRDY)`. Effet (observations de l'outil) : la première divergence de lecture CD recule de la ligne 35 à la ligne 1204 de la trame 490 ; l'écart 581 (8,26 %) disparaît, 1203 devient 1202 (5,2 %), NiGHTS inchangé (même md5 de banc). Nouveau : 790-791 (19,7 %, off=-1), une transition décalée d'une trame. Reste : une dérive régulière de ~4 cycles par itération de la boucle d'attente BIOS (`0x3b70..0x4c6e`) côté m0boy, qui cumule ~560 cycles et fait arriver le rapport d'état périodique après la lecture de `CR3/CR4` ; elle n'est pas encore expliquée (le `t=` de la trace d'instructions m0boy est par lot, pas par instruction).

### Rally : comparaison par instruction de la boucle BIOS (non conclusive)

Traces `REF_INSTR` (Saturnus) et `DEEPEEL_SAT_INSTR` (m0boy) de la boucle `0x42ec..0x4300` / `0x3b70..0x4c6e`, trame 490.
Constats : (1) Saturnus journalise les créneaux de délai à part, m0boy les fusionne avec leur branchement ; (2) le coût
d'une lecture CD est imputé à l'instruction suivante côté Saturnus, à l'instruction elle-même côté m0boy, donc la
comparaison doit se faire sur des cumuls entre jalons, pas par instruction ; (3) sur la grande itération (260 contre 264
cycles) les deux côtés ne prennent pas les mêmes branches (`0x3b80` : `0x3b82` contre `0x3b9c`), ce qui indique une
différence d'état (donnée lue) et pas seulement de coût. Prochaine étape : comparer les valeurs lues par la boucle
(registres CD et RAM) à la première divergence de branche, pas les coûts.

### Recette : tracer une boucle du BIOS des deux côtés (2026-12-18)

La sonde `REF_INSTR` de `satref` fonctionne (elle n'est pas dans le bloc `DebugMode`) : `REF_INSTR=1 REF_INSTR_FRAME=F
REF_INSTR_END=F2 REF_INSTR_LO=hex REF_INSTR_HI=hex` écrit `instr f= pc0= pc1= d= t=` sur le **stderr du producteur**, que le
watch ne relaie pas : lancer `--reference-producer` sur un script `exec satref "$@" 2>ref.err`. Les numéros de trame de
`satref` sont ceux de m0boy **+1** (m0boy `DEEPEEL_SAT_INSTR=F:LO:HI:FIN` ; comparer ref 490 à m0boy 489). Les deux
traces doivent se comparer sur les jalons, pas ligne à ligne : m0boy fusionne le créneau de délai avec son branchement et
`t=` est la phase vidéo, pas un horodatage.

Mesure (trame ref 490, boucle `0x42ee`, durée entre deux passages) : le petit tour coûte 84 cycles des deux côtés ; le
grand tour 260 côté référence contre 240 côté m0boy dans cette comptabilité (`d` somme, sans le coût des lectures CD
imputé à l'instruction suivante côté Saturnus) : la comptabilité n'est donc pas comparable telle quelle ; la
comparaison utile reste les horodatages absolus aux mêmes jalons.

**Localisation de la dérive (cumuls aux jalons, grande itération de `0x42ee`, ref 490 / m0boy 489).** Les cumuls
concordent à ±1 jusqu'à `0x4c06` ; l'écart de +4 cycles (m0boy plus lent) apparaît au passage de la copie d'octets
`0x4c52..0x4c6e` (`mov.b @(n,R4),R0` / `mov.b R0,@(n,R5)`, puis `mov.l @(4,R4),R3`), exécutée deux fois : côté référence
les trois lectures coûtent 2, 3, 3 cycles au premier passage puis 2, 2, 2 au second ; côté m0boy 3, 3, 3 aux deux
passages. Le surcoût de lecture dépend donc de l'état du bus (lecture suivant des écritures du même passage ou lecture
consécutive à la même zone), pas de l'opcode. Piste : le modèle de tampon d'écriture / d'accès séquentiel RAM de m0boy
(`extra_cycles`, `owed`) ; trouver l'adresse de `R4`/`R5` (RAM haute ou basse) et comparer avec `SH7095_mem_timestamp`
de Saturnus. Non corrigé.

**Trace fine de la copie `0x4c50..0x4c6e` (R4 = `$06001f98`, R5 = `$060003a8` puis `$06001fb0`).** `DEEPEEL_SAT_INSTR`
affiche maintenant `r4 r5 bu ma` (bus_until, MA_until) ; côté référence, la sonde `REF_INSTR` de `ss.cpp` imprime
`r4 r5 mem ma` (`SH7095_mem_timestamp`, `MA_until`) : pour l'avoir, recompiler `ss.cpp` avec les options de
`compile-satref.sh` (`-iquote ref/waterbox/ss -Iref/waterbox/emulibc -DLSB_FIRST -include cstdio …`) et relier un
`satref_probe` (le binaire `satref` n'est pas touché). Coûts par instruction, passage 2 (même ligne de cache en lecture,
écriture dans la ligne voisine) : référence 4c54:1 4c58:2 4c5c:2 4c60:2 4c64:2 ; m0boy 4c54:2 4c58:3 4c5c:3 4c60:3
4c64:3. À l'entrée de la boucle `MA_until` de m0boy est déjà 12 cycles devant le bus (`bu`=…153, `ma`=…165) alors que la
référence est à +0/−1 (`mem` 471814, `ma` 471813) : l'écart ne naît pas dans la boucle mais dans le **reliquat de
`MA_until` laissé par l'instruction précédente** (la lecture/attente `0x4be4…0x4c0c` côté m0boy). Prochaine étape :
tracer `ma` aux deux côtés sur `0x4be4..0x4c0c`.

**Séquence `0x4be4..0x4c0c` (trace des deux côtés, trame ref 490 / m0boy 489).** Opcodes : `4bee` `mov.l @(1,R15),R0`, `4bf0`
`and #0x0f,R0`, `4bf8` `mov.w @(pc,…),R3` (ROM), `4c04` `lds.l @R15+,PR`, `4c06` `mov.l @R15+,R13`, `4c08` `rts`. Côté
référence ces instructions coûtent 1 cycle chacune sauf `4bec`/`4c0c` (2), et `MA_until` ne bouge qu'en deux sauts de
+6 (aux `4bfc` et `4c08`) ; côté m0boy `4bf0` et `4c04` coûtent 2 et `ma` monte à chaque lecture de pile
(+5, +3, +3 de `4c04` à `4c08`). Soupçon : la lecture de pile en cache (`cache_read` hit : `ma = max(ma, now+2)`)
est facturée au CPU par la lecture suivante, alors que Saturnus ne relève `MA_until` que pour le premier accès
d'une ligne. **Correction** : ce soupçon est à écarter. Le `pc0` de la sonde de référence est l'adresse en cours de
**fetch** (IF), l'opcode exécuté est deux instructions derrière : décaler les lignes de la référence de deux instructions
avant de comparer (les sauts de `MA_until` de la référence à `4bf2`, `4bfc`, `4c08` sont ceux des opcodes `4bee`, `4bf8`,
`4c04`, et correspondent aux sauts de m0boy à `4bee`, `4bf8`, `4c04`). Après ce décalage les coûts de `4bf0` (2) et
`4c04` coûte comparable des deux côtés ; l'écart de +4 cycles se situe donc **après** `4c06` : retour `rts` de `4c08`
(créneau de délai `mov.l @R15+,R14`) puis le code appelant jusqu'à `4b76` ; à comparer avec le même décalage.

### NiGHTS 361 et 495 avec le vrai BIOS (watch 600 trames)

Watch `--frames 600 --diverge-pct 5` avec `--bios` (vrai BIOS des deux côtés) : seuls 361 (99,9 %, `off=-1`) et
495 (9,1 %, `off=0`) dépassent 5 %. À 361 Saturnus affiche le logo « SEGA SATURN » et m0boy un écran noir ; à 495
Saturnus montre une bande blanche de 32 px au bord droit pendant une trame, m0boy un écran noir. Ce sont deux
évènements d'une seule trame du BIOS, absents de l'autre côté à la même trame : la séquence de démarrage du BIOS
a une trame de décalage de phase sur ce disque, comme la boucle d'attente CD du BIOS de Rally (344 contre 348
cycles). Une seule cause probable (durée d'une attente CD du BIOS), non prouvée ; à vérifier en comparant le
numéro de trame de ces deux évènements dans les deux traces avec la commande CD en cours.

## NiGHTS 361/495 : timing CD du boot, essais écartés (2026-12-18)

Comparaison de la séquence de commandes CD du BIOS (`cdw of=6` de Saturnus contre `DEEPEEL_SAT_CDCMD=1`),
trames alignées (étiquette Saturnus − 1) : les 20 premières commandes tombent dans les mêmes trames ; la
21ᵉ (`5100`, Get Status après le Play 0x10 de 16 secteurs) arrive une trame plus tard côté m0boy (PEND d'une
trame de retard), ce qui est la cause commune de 361 (logo) et 495 (bande blanche).

Essais, tous **écartés** faute de gain mesurable ou à cause d'une régression :

- Authenticate (`0xE0`) : −1 secteur en mode référence (trois horloges secteur, comme `cdb.cpp` : 256000 +
  SEEK_START 2 + 1 de PLAY) aligne la commande `e100`. **Conservé** (m0boy, commité) : watch 1600 trames
  sans régression, mais la commande 21 reste une trame en retard. Le md5 du banc passe de c6e315f2… à
  90d3de86… (nouvelle référence).
- Secteur lecteur à 179 160 cycles (horloge de points 320, div 65 : valeur observée dans le journal
  `secdeliv` de Saturnus) au lieu de 190 909 : les secteurs et la commande Play coïncident (premier secteur
  à 1 % près) mais le watch régresse massivement (755-1019, 1383-1598 > 5 %) : cause : les
  compteurs du CD sont en cycles SH-2, alors que Saturnus les tient en horloges CD (conversion à chaque
  changement d'horloge de points, 320 au BIOS → 352 en jeu) ; un changement d'horloge en cours de décompte
  n'est pas rééchelonné. Le correctif propre est de tenir les compteurs du CD en horloges CD.
- Rechargement du compteur périodique (187 065 horloges) à chaque StartSeek, comme `cdb.cpp:1567` : sans
  effet sur la séquence.

Piège de mesure : le `t=` de Saturnus et la `phase=` de m0boy n'ont pas la même origine d'une trame à
l'autre (écart constant ~94-138 k cycles dans la trame 228-229) ; seules les trames et les intervalles à
l'intérieur d'une même trame sont comparables.

## NiGHTS 361/495 : séquence de commandes CD du boot, essai non retenu (2026-12-18)

Comparaison commande par commande (`DEEPEEL_SAT_CDCMD=1` contre le journal `REF_CDLOG` de Saturnus) :

- Après l'authentification à trois secteurs, les commandes 0 à 19 coïncident ; la 20 (`5100`) arrive une trame trop tard.
- Les compteurs du lecteur sont en cycles SH-2 : au changement d'horloge SMPC (320 → 352) ils doivent être
  rééchelonnés de 61/65 (comme les compteurs en cycles CD de Saturnus). Sans cela, passer l'horloge secteur à
  179160 cycles (320) régresse massivement.
- Fin de lecture (cdb.cpp) : après le dernier secteur, le lecteur continue à tourner ; chaque tick remet le compteur
  périodique à 17712, et le 3e rapport périodique qui voit la fin atteinte lève PEND, soit
  `3 ticks + 17712` horloges CD. Avec ce modèle, les commandes 20 à 23 coïncident.
- Après `Init CD`, Saturnus conserve l'enregistrement racine lu par l'authentification : avec `root_cached` conservé,
  les commandes 0 à 31 coïncident (restent les 32-34, une trame d'écart).
- Résultat : 361 et 495 restent > 5 % (pas de changement), et le modèle de fin à 3 ticks fait régresser la trame
  1509 (75 %), alors que l'ancien modèle (2 rapports) régresse 755. Les deux modèles « tiennent » donc sur des
  plages différentes : un second écart de timing en jeu se compense avec l'ancien modèle. Le balayage 2/3/4 ticks en
  jeu n'y change rien.
- Décision : aucun de ces changements n'est commité (le gain de fidélité du boot dégrade la synchro en jeu). Le patch
  complet est conservé dans `output/nights/cd_boot_timing_wip.patch` (ignoré du dépôt) pour reprise.

### Séquence des commandes CD jusqu'à la trame 1560 (2026-12-18)

Journal Saturnus `REF_CDLOG=1` jusqu'à 1560 contre `DEEPEEL_SAT_CDCMD=1` (étiquettes Saturnus −1) :

- Décalage de trame (nous − Saturnus) : 0 jusqu'à la commande 19, puis +2/+3/+6 sur la lecture du répertoire
  (commandes 20-24), qui se résorbe à 0 à la commande 26 (trame 370), puis ±1 trame en alternance (le jitter d'une
  boucle de sondage).
- Première différence d'**opcode** : commande 419 (trame ~494, au voisinage de l'écart d'écran 495). Entre deux
  `5100` (état), Saturnus émet `0000, 0000` là où nous émettons un `5100` supplémentaire : le logiciel sonde une fois
  de plus chez nous, donc un drapeau de statut CD change de valeur à un instant différent de quelques milliers de cycles.
- Piste suivante : tracer quel bit de HIRQ/CR le sondage de la commande 419 consomme (écart de ~3000 cycles entre
  les deux `5100` consécutifs chez nous, contre 1212 chez Saturnus).

### Rapports périodiques de Saturnus pendant le PLAY (2026-12-18)

`REF_PERLOG=1` : dans la phase 1 (PLAY) de Saturnus, un rapport SCDQ part **à chaque tick de secteur**
(intervalle 179160 cycles à 320, 190904 à 352, soit 17712 horloges CD après chaque tick), y compris les ticks
qui ne livrent pas encore de secteur (trames 489-493 de NiGHTS) ; ensuite phase 2 (rapport de fin, PEND) puis
phase 3 (période idle de 187065 horloges CD). Nous n'émettons qu'un rapport idle par trame dans ce créneau, donc
un SCDQ manque au sondage logiciel du BIOS (le `5100` supplémentaire de la commande 419).

Essais (patch `output/nights/cd_boot_timing_wip2.patch`, non commité) : rapports par tick après la fin de lecture
seulement → la première différence d'opcode passe de la commande 419 à 993 (trame 495), la plage 361/495 d'écran
reste ; rapports par tick aussi pendant la recherche → pire (393) ; `DEEPEEL_SAT_SPIN=1` → pire (792). Il faut un
vrai modèle de la phase PLAY (tick de secteur avant livraison, phase 2/3) plutôt que des compteurs séparés.

### Mesure de l'usage GPU du processus (2026-12-18)

`gpu_busy_percent` mesure tout l'iGPU (bureau compris). La mesure par processus vient de `fdinfo` DRM d'amdgpu :
`grep drm-engine-gfx /proc/<pid>/fdinfo/*` (compteur cumulé en ns de temps d'engin graphique). Deux relevés à quelques
secondes d'écart, `deepeel saturn play` sur Sega Rally (attract, rastériseur VDP1 Vulkan actif, sortie directe) :
+1,64 s de temps gfx sur ~6 s de mur, soit **~27 % de l'engin gfx** (REMBRANDT/RADV) ; moyenne depuis le démarrage
~13 %. Observation de l'outil, pas une mesure de matériel Saturn.

**Dérive du BIOS : la thèse « phase de bus » est réfutée (2026-12-18).** Balayer la phase de la grille de bus
(`DEEPEEL_SAT_BUSPH` 0..3, ou `(cycles - video_phase) & 3`) ne change aucune durée d'itération (84/264 contre 84/260 ;
grande itération 970 contre 966) : la grille est déjà alignée à l'entrée de la boucle (`K = cycles - video_phase` est
multiple de 4) et un décalage de grille ne fait que renommer le temps, `bus_until` s'enchaînant depuis les fins
précédentes. À retenir pour comparer : (1) la trace de m0boy affiche maintenant `t`, `bu`, `ma` en échelle de trame
(`video_phase + owed + extra_cycles` ; bus et MA moins `cycles - video_phase`), la même que `t`/`mem`/`ma` de la sonde
Saturnus ; (2) la sonde imprime après chaque pas, `pc0` est l'adresse de **fetch** (instruction exécutée = `pc0 - 4`),
donc apparier la ligne m0boy `P` à la ligne Saturnus `P + 4` ; (3) l'étiquette de trame Saturnus = trame m0boy + 1.
Localisation : la dérive naît d'un écart de 1 cycle par passage à `lds.l @R15+,PR` (`0x3bc0`) : m0boy 2 cycles (attente
`MA_until` post-corps de `dly_special`, parité `pc & 2 == 0`), Saturnus 1 (la ligne Saturnus a `ma = t + 1`, pas d'attente).
Ce décalage de 1 cycle est ensuite amplifié par la grille `(x+4)&~3` sur les trois écritures de pile `0x3b6e..0x3b74` (6 cycles
contre 3). Essai : supprimer l'attente post-corps pour `lds.l/ldc.l` (`4n26/4n27`) corrige exactement les périodes
(344/344, 475/475) mais **dégrade Rally** (somme des écarts 398 → 784, 38 trames > 5 % contre 3) : la règle doit dépendre
d'autre chose (état de ligne de cache, parité du pc suivant, ou ordre du remplissage de ligne), à isoler ; non gardé.

Deux variantes plus fines ont aussi été essayées et rejetées (Rally 2000 trames, somme des écarts d'écran, base 398,
>5 % : 3) : (a) garder l'attente de fetch préalable des `lds.l`/`ldc.l` mais supprimer l'attente post-corps (752, 36
trames > 5 %) ; (b) n'attendre qu'après une branche prise, d'où viennent les deux cas `0x4b80`/`0x1c9c` où Saturnus
coûte 2 (810, 37). Observation : dans Saturnus, 25 `lds.l @Rm+,PR` de la trame 490 coûtent 1 (20 cas) ou 2 (5 cas,
`ma = t+1` dans les deux) alors que m0boy coûte 2 sur tous les pc alignés ; l'attente dépend donc d'un état qu'on ne
modélise pas encore (probablement l'ordre du remplissage de ligne / de l'`MA_until` hérité de l'instruction
précédente). Le comportement actuel reste le meilleur ajustement mesuré sur Rally.

Variante (c) : n'attendre après `lds.l`/`ldc.l` que si `MA_until > t + 1` (ignorer la seule montée plancher d'un hit) : somme 549, 45 trames > 5 % — rejetée aussi. Quatre essais, tous pires que la base : le défaut de modèle n'est pas dans la valeur de l'attente post-corps.

Variante (e) : `lds.l`/`ldc.l` n'attendent que `bus_until` (pas `MA_until`) après le corps. Périodes de la boucle BIOS exactes (344/344, 475/475) et Rally inchangé (somme 402 contre 398, 3 trames > 5 %), **mais NiGHTS 2200 trames se désynchronise** (somme d'écarts 576 → 41527, 820 trames > 5 % contre 23 ; de nouvelles divergences dès la trame 756) : l'attente sur `MA_until` des `lds.l` est calibrée par NiGHTS. Le défaut est donc ailleurs ; l'écart à Saturnus en `0x3bc0` doit venir de l'état `MA_until` hérité, pas de la règle post-corps. Rejetée.

**NiGHTS trame 361 (écart d'écran 99,91 %) : mesure d'instructions (2026-12-18).** Trace des deux côtés
(`desync run --watch --movie …bk2 --reference-producer satref_err.sh`, `DEEPEEL_SAT_INSTR=360:0:ffffff:360`,
`REF_INSTR_FRAME=361`) : la trame ne contient qu'une boucle d'attente BIOS (`pc 0x2b0`, période 5 cycles) ; m0boy y
entre à `t=13900` contre `13981` pour Saturnus, soit **81 cycles d'avance** à l'ouverture de la trame (≈ 20 itérations
de la dérive de ±4 de la boucle d'attente CD). L'écart d'écran de la trame vient donc de la phase de sortie de la
boucle par rapport au VBlank, pas d'un affichage faux : la cause reste la dérive de la boucle BIOS (voir plus haut).
Note de trace : à la trame 700 de NiGHTS la sonde et la trace m0boy n'impriment rien en `watch` ; la trame 361 fonctionne.

**NiGHTS trames 400-500 : le même écart sur `lds.l`, mais pas seulement (2026-12-18).** Trace par instruction des deux
côtés (`DEEPEEL_SAT_INSTR=400:0:ffffff:500`, `REF_INSTR_FRAME=401`, `REF_INSTR_END=501`, `--frames 505`) : la
sortie ne vient qu'avec une plage de trames (une trame isolée après la 361 reste vide). Le `lds.l @R15+,PR` de
`0x1cfc` (fonction `0x1cf4`-`0x1d08` du BIOS) coûte 2 chez nous contre 1 dans la référence, 82 fois sur 82 : le
même écart que Rally à `0x3bc0`. La même fonction montre +1 sur `mov.l @(disp,PC)` (3 contre 2), `jsr`+créneau (4
contre 3) et `rts` (3 contre 2), ce qui indique que l'écart n'est peut-être pas propre au `lds.l` ; l'appariement
par adresse est toutefois faussé sur les branches avec créneau de délai. Limite de la mesure : sans
`DEEPEEL_SAT_NOCHAIN=1` les pas chaînés ne sont pas tracés côté m0boy (100 lignes par trame contre ~2000 pour la
référence), donc la comparaison d'une fonction complète demande ce réglage. Autres écarts relevés : `bf/s` à
`0x2b4` (3 contre 2, 1215 fois sur 1216) et à `0x4f0` (3 contre 9, la référence y attend le bus).

**Trace complète de `0x1cf4` (NiGHTS trame 420, `DEEPEEL_SAT_NOCHAIN=1`, 2026-12-18).** Le retour du `jsr` et la
suite (`lds.l`, `bra`, `rts`) prennent 10 cycles des deux côtés ; les écarts se limitent à deux +1 de m0boy : le
`mov.l @(disp,PC)` d'entrée (3 contre 2) et le `lds.l @R15+,PR` (2 contre 1). Dans Saturnus (`sh7095.inc`
l. 2273), l'attente `MA_until` se fait **au début de la lecture de l'instruction suivante** (`if(timestamp <
MA_until - ((PC&2)<<28)) timestamp = MA_until`), pour tout type d'instruction ; m0boy la fait avant l'opcode
(`bus_fetch_wait`, sauf instructions `dly_special`, branches et multiplications) ou après le corps pour les
`dly_special`. Correction : cette piste est la variante (1) déjà mesurée (pas d'attente après le corps pour `lds.l`/`ldc.l`,
l'attente du pas suivant restant par `bus_fetch_wait`) : périodes de boucle exactes, Rally 783,7 au lieu de 397,8.
Le reste à expliquer est donc ce que les trames Rally perdent sans cette attente (pas suivant `dly_special`, branche
ou multiplication, qui sautent `bus_fetch_wait`) ; la règle réelle est à chercher de ce côté.

**Variante (f) : l'attente après le corps n'est gardée que si le pas suivant saute `bus_fetch_wait` (2026-12-18).**
Principe : l'attente `MA_until` du pas suivant se fait exactement une fois, par `bus_fetch_wait` du pas suivant, ou
après le corps de `lds.l`/`ldc.l` si le pas suivant la saute (instruction `dly_special`, branche inconditionnelle à
créneau, `DLYIDIF`). Implémentation : au `complete:` des `dly_special`, lire l'opcode à `next` (`saturn_peek`) et ne
garder `extra_cycles += mu - t` que dans ces trois cas. Rally 2000 trames (référence : somme 397,8, 3 trames > 5 %) :
tous les cas **151** (17 trames > 1 %, 4 > 5 %) ; `dly_special` seul 395 ; branche/multiplication seules 846,5 ;
`dly_special`+branche 422 ; `dly_special`+multiplication 378. Seule la règle complète tient, ce qui la rend plus
vraisemblable qu'un réglage. NiGHTS 2200 trames : 361 (99,91 %) et 495 (9,09 %) inchangés, mais l'événement de 75 %
passe de la trame 2136 à 2093 et la somme de 576,7 à 749,3 (36 trames > 5 % contre 23). Non retenu par défaut
(NiGHTS prioritaire) ; à reprendre en cherchant ce que NiGHTS calibrait sur l'ancienne attente double.

**Rally trame 784 (9,37 %) : fondu du logo SEGA Sports en avance (2026-12-18).** Images du dump
(`rally-watch/f5/flight/diverge-f784/screens`) : même dessin, boîte englobante des pixels écartés x 45-307, y 90-167
(le logo), m0boy plus lumineux que Saturnus. C'est la progression du fondu qui diffère (environ une trame d'avance
côté m0boy), pas un défaut de rendu : même famille que NiGHTS 361 (avance de phase). Les variantes d'attente de
`lds.l` ne changent pas ce 9,37 %, ce qui place sa source en amont (décompte de trames du BIOS/jeu).

**Rally trame 1202 (5,22 %) : particules de poussière (2026-12-18).** Même voiture, même décor ; seuls les sprites de
poussière diffèrent (boîte x 4-191, y 109-219, 4705 pixels), c'est-à-dire un système de particules dont les
positions dépendent d'une valeur aléatoire (graine ou compteur libre lu pendant l'animation). Même famille que 784
et NiGHTS 361 : la phase de cycle en amont, pas le rendu VDP1.

## NiGHTS 361 : l'avance de phase vient d'une attente du 68k son (18 décembre 2026)

Chaîne de causes remontée à la trace instruction par instruction (trames 353-355, bornes d'adresse `ffffffff`
indispensables : le maître exécute en `0x06011254` / `0x06012fdc`, hors des bornes `ffffff` des essais précédents) :

- la boucle de remplissage `0x2ac-0x2b8` (trame 357) a la même période et le même nombre d'itérations des deux côtés ;
  l'avance de 1121 cycles existe déjà à l'entrée de la trame 355 ;
- elle vient d'une **attente du SH-2 sur sound RAM `0x25a00700`** (`0x06012fdc-0x06012fee` : décompte de 100 itérations de
  5 cycles, puis lecture lente `mov.b @r5` de 49 cycles, période externe 553 cycles, identique des deux côtés) ;
  deepeel voit la réponse du 68k son au **5e sondage** (t=16398), la référence au **7e** (t=17520) : 2 périodes × 553 ≈ 1106
  + 16 de phase = les 1121 cycles ;
- donc la boucle SH-2, les temps d'accès et le décompte sont exacts ; c'est le **temps de réponse du pilote son 68k** qui
  diffère (deepeel répond plus tôt). Pistes non encore testées : timing des instructions du cœur 68k de `md_full` contre
  `M68K` de Saturnus (`mul`/`div`, `move`), tranche de 64 cycles de `saturn_snd_tick` contre `SOUND_Update` à chaque accès
  SH-2 à la sound RAM, retard de visibilité d'une écriture SH-2 en sound RAM.

Correctif trouvé en chemin, validé : **SNDON/SNDOFF prennent effet après le dispatch SMPC de 92 horloges** (Saturnus
`smpc.cpp`, `SMPC_EAT_CLOCKS(92)` puis `TurnSoundCPUOn`), alors que deepeel démarrait le 68k à l'écriture de la commande.
Appliqué dans `saturn_smpc_service` (m0boy `saturn_devices.c`), délai de complétion = 92 horloges SMPC comme RESENAB/RESDISA.
NiGHTS 2200 trames : somme 576,7 → 448,0 ; trames > 5 % : 23 → 2 (361 et 495 restent). Rally 2000 trames : somme 397,8 →
440,2, > 5 % : 3 → 5 (les dumps restent 784 et 1202) — régression légère assumée, la règle est celle de Saturnus.

### 68k son : états d'attente des mots de préfetch jetés (18 décembre 2026)

Trace Saturnus (`REF_SNDR`, journal des lectures/fetchs du 68k à l'horodatage 68k) contre m0boy sur la boucle de scrutation du pilote son (0x11da–0x11fe, 8 itérations lisant 0x700+n·0x10) : une itération coûte **58** cycles dans Saturnus, **54** chez nous. Cause : une branche prise sans mot d'extension (Bcc.b/BRA/BSR.b), RTS/RTE/RTR, JMP/JSR `(An)` et l'entrée d'interruption lisent un mot de préfetch qu'ils jettent aussitôt (comptes de lectures du manuel 68000) ; le cœur ne lisait que les mots réellement consommés, donc 2 cycles d'attente (RAM son : lecture 4+2) manquaient par flux. Correction dans `md_full_cpu.c` (`MD_BRANCH_FLUSH_WAIT`, nul hors `MD_EXT_BUS`).

Mesures (observations de l'outil) : NiGHTS 2200 trames, somme des écarts 448,0 → 367,4, 2 trames > 5 % (361 : 99,9 %, 495 : 9,1 %) inchangées ; Rally 2000 trames 440,2 → 398,9, > 5 % : 5 → 3. Les périodes du timer A se répartissent maintenant comme Saturnus en 90 ou 91 échantillons (23040 / 23296 cycles) au lieu de 89 (22790). La trame 361 n'est pas encore résolue : reste à comparer la phase de la boucle de scrutation par rapport au timer sur plusieurs périodes.

Piste suivante pour 361 (mesurée le 18 décembre 2026) : Saturnus répartit les périodes du timer A entre 90 échantillons (≈55 %), 91 (≈35 %) et 89 (≈8 %) ; m0boy donne surtout 90 et trop peu de 91 (période moyenne ≈23010 contre ≈23140). Les échantillons SCSP ne sont traités qu'à la fin d'une tranche du 68k (≥ 64 cycles), alors que Saturnus les traite au franchissement exact du multiple de 256. Essai : découper la tranche à chaque frontière d'échantillon — correct en principe mais ~50× plus lent (51 trames en 35 min, le raccourci des boucles d'attente est coupé à chaque appel), donc retiré. À refaire en gardant les raccourcis : traiter les échantillons avec leur date exacte dans la tranche (date de la frontière, sans interrompre le 68k) plutôt qu'en tranches plus courtes.

Essai « échantillons à date exacte » (18 décembre 2026) : traiter chaque échantillon SCSP au franchissement du multiple de 256 par le 68k, depuis le rappel de niveau d'interruption (sans couper la tranche), donne 12 % / 73 % / 12 % de périodes à 89 / 90 / 91 échantillons (Saturnus ≈ 8 / 55 / 35). NiGHTS 700 trames inchangé (361 et 495 identiques), Rally 2000 trames 398,9 → 419,8 (> 5 % : 3 → 4) : retiré. Le manque de périodes à 91 échantillons vient de la latence IRQ→écriture (phase de la boucle principale du pilote par rapport au timer), pas de la date des échantillons.

## 68k son : RTS et JSR, boucle principale à 632 cycles (18 décembre 2026)

Trace instruction par instruction de la trame 330/331 (m0boy vs Saturnus) : la boucle principale du pilote son (section 0x1094 + boucle de sondage 0x11d6–0x11fe) durait 640 cycles contre 632 pour Saturnus. Écarts : RTS 22 contre 18 cycles et JSR (d16,PC) 22 contre 20 (Saturnus ne lit qu'un mot de préfetch à la cible, le mot suivant est lu par le fetch de l'instruction suivante). Corrigé dans `md_full_cpu.c` (sous `MD_EXT_BUS` avec attentes de lecture) : la boucle fait désormais 632 cycles exactement. Effet mesuré : NiGHTS 700 trames inchangé (361 et 495 restent), Rally 2000 trames 398,9 → 423,2 de somme (phase chaotique, 784 et 1202 inchangés). Le 361 n'est donc pas résolu par la période de la boucle ; reste la latence IRQ→écriture et la phase du minuteur A.

### Mesures complémentaires (18 décembre 2026, suite)

- Avec la boucle à 632 cycles, le mélange des périodes du minuteur A côté m0boy devient 10 % / 49 % / 37 % (89 / 90 / 91 échantillons) contre 8 / 55 / 35 % pour Saturnus ; le nombre cumulé de coups de minuteur par trame est identique à celui de Saturnus de la trame 100 à la 357 (écart constant de 156, dû au début du journal).
- Granularité des tranches du 68k son ramenée de 64 à 8 cycles : 361 (99,91 %) et 495 (9,09 %) identiques au pixel près → la phase de découpage SH-2/68k n'est pas la cause.
- La latence commande→acquittement (1,3 à 6,3 k cycles) est celle de la fin du handler du minuteur A (8 × 672 cycles de la boucle 0x2dac/0x2e14/0x11cc, identique des deux côtés) ; elle dépend donc de la phase du coup de minuteur par rapport à l'écriture SH-2 (écarts de ±2 k cycles entre m0boy et Saturnus selon la trame), pas de la longueur du handler. Reste à expliquer cette phase : elle accumule l'historique des quantifications 89/90/91 depuis le boot.


## Rapport d'horloge 68k exact et timers SCSP (18 décembre 2026)

- **Rapport SH-2 → 68k.** Saturnus (`smpc.cpp`) convertit avec `11289600 × diviseur / 1746818182`, soit 0,420092 (diviseur 65) et 0,394240 (diviseur 61). m0boy utilisait 0,420 et 0,394 : un écart de 0,02 % à 0,06 % qui s'accumule en milliers de cycles 68k sur les 105 premières trames. Le budget du 68k passe en `int64`, au millionième de cycle. Sega Rally 2000 trames : somme des écarts 423,2 → 402,3, trames > 1 % : 154 ; NiGHTS : 361 (99,91 %) et 495 (9,09 %) inchangées au pixel près.
- **Timers SCSP, essai écarté.** Saturnus clocke les timers sur un compteur global d'échantillons (bit `ctl-1` de N, front montant) et applique le rechargement au prochain front, sans redémarrer le prédiviseur à l'écriture. Implémenté tel quel, le déphasage T0/T1 des premières trames tombe à ±1 échantillon, mais Sega Rally se dégrade (somme 423 → 493) et NiGHTS ne bouge pas. Non conservé : le décalage de phase global N dépend du temps de boot, que le BIOS HLE ne reproduit pas. Diff dans le journal de session, à reprendre avec un compteur N ancré sur SNDON.
- **Mesure à la trame 105 de NiGHTS.** Le SH-2 écrit la première commande 1026 cycles après un hit du timer B chez Saturnus, 8328 chez m0boy ; la latence d'acquittement en découle (5874 contre 1858).

### NiGHTS : où le jeu prend de l'avance avant 8800 (18 décembre 2026)

Watch 8611 trames, seuil 3 % (observations de l'outil). Écarts > 5 % : 361, 495, 2532 (5,2 %), 4431 (8 %), 4759, 6586,
7743, 7919 (7,6 %), 8531 (5,9 %) ; ils sont isolés (fondus, barres) et ne s'accumulent pas. L'écart d'écran reste sous
3 % jusqu'à 8523, puis **croît régulièrement** (9,6 % à 8543, 25 % à 8561, 52 % à 8605) : c'est la vraie divergence du
jeu, 240 trames après le chargement du niveau 2 (cadence CD divergente à 8287). L'appariement oscille 0/-1 une trame sur
deux (le jeu avance par pas de 2 trames) donc il ne mesure pas une dérive : pas de dérive régulière visible entre 1500
et 8160, l'écart de phase se produit aux chargements (1495–1700, puis 8162–8380 où l'appariement bascule à chaque
trame). Pas de dérive d'une trame tous les 4 000. Piste : l'avance se crée pendant le chargement du niveau 2.
Essai SNDON retardé (7854 cycles) : 361 se résout, 495 reste ; non retenu.

Mesure du compteur de jeu `060FFC0C` (octet bas `+FFC0F` du bloc `wram`), DSY wram+sound de deepeel sur 8600 trames contre
la capture Saturnus du watch, lu à 23 trames de 100 à 8500 (observation de l'outil) : deepeel est **en avance de 2
constamment**, depuis la trame 100 jusqu'à 8500 (0/2 à 100–900, 4f/51 à 1000, 2c/2e à 2000, 8e/90 à 8500 ; un 3 isolé à
5000). Ce n'est donc ni une dérive ni un saut vers 8000 : l'avance de deux incréments est posée au démarrage (avant la
trame 100, voir la divergence de démarrage BIOS/CD) et reste stable. Le nombre d'octets WRAM différents hors BIOS
croît lentement (1 249 à 2000, 10 620 à 4000, 15 633 à 6000, ~20 000 à 8300) sans marche à 8523 : le bruit de phase
masque la divergence du boss, qui n'est visible qu'à l'écran.

### Appariement d'écrans : meilleur décalage ±3 dès un écart visible (18 décembre 2026)

`flightrec.c` ne cherchait un meilleur appariement (±1) qu'au-dessus du seuil de divergence. Un jeu qui met l'image à
jour une trame sur deux montre alors la phase d'une trame comme 2–3 % d'écart « constant ». Le watch essaie désormais
les décalages −3..+3 dès que l'écart dépasse 0,05 %. Mesure NiGHTS (observation de l'outil, n13) : 500–1500 exact à
0,00 %, 8400/8464 à 0,04/0,01 % (dumps forcés), mais l'écart moyen 2–3 % de 2500 à 7500 reste (ce n'est donc pas qu'un
décalage), et le boss reste divergent : 2,4 % à 8523, 9,6 % à 8543, 25 % à 8561, 52,5 % à 8605, 61 % à 8669. À 8523 le
fondu d'entrée du niveau est plus blanc chez deepeel (trame 8521 appariée à 8523, décalage −2) : deepeel est en retard
d'environ deux trames sur le fondu du niveau boss alors que le compteur `060FFC0C` est en avance de 2 depuis la trame 100.
`DEEPEEL_DUMP_AT` n'écrit que le premier dump tant que le seuil `--diverge-pct` n'est pas franchi (verrou) : utiliser
`DEEPEEL_DIVERGE_RELATCH=1` avec un seuil bas.

### NiGHTS 8226-8245 : histogrammes de PC complets, deepeel contre Saturnus (2026-12-18)

`DEEPEEL_SAT_HISTDUMP` et `REF_HISTDUMP` (fenêtre 8226:8245, 20 trames) : le même code domine des deux côtés (boucle de copie `06007040`–`060070b0`, attente esclave `06005f90/fa0`). Totaux d'instructions par seau de 16 octets, observations de l'outil : maître 4 834 952 (référence) contre 4 509 363 (deepeel), −6,7 % ; esclave 2 786 008 contre 2 237 511 (boucle d'attente, dépend du phasage). Plus gros écarts maître : `06007070` −146 k, `06007080` −138 k, `060070b0` −138 k, `060070a0` +112 k, `06007040` +126 k (absent de la référence). Le code exécuté est donc le même mais ses répartitions par seau diffèrent : le phasage de la boucle de copie (début/fin de tranche de trame) n'est pas le même, sans qu'un coût d'instruction précis soit isolé. Les trames de la fenêtre ne sont pas appariées à l'identique (décalage de 1 trame), donc ces totaux ne prouvent pas un débit différent. Piste suivante : fenêtrer sur un nombre de tours de boucle plutôt que sur des trames.

### NiGHTS 1500-1800 : l'appariement change de parité, sans écart d'image (2026-12-18)

Le jeu met l'écran à jour toutes les 2 trames, donc les décalages 0 et −2 donnent le même écart (0,000 %). Dans `n13/watch.log`, l'appariement est 0/−2 jusqu'à 1535, passe à −1 (parité impaire) de 1536 à 1654 avec écart 0,000 %, revient à 0/−2 de 1655 à 1800+, puis reste à −1 de 2000 à 8000 (et −2/−3 vers 8000-8500). Ce n'est pas un écart d'état mais un **décalage d'une trame de la mise à jour de l'écran** (échange de tampon VDP1 / fin de tracé sur l'une ou l'autre trame) qui bascule plusieurs fois avant 2000. Piste : mesurer, des deux côtés, la trame (et le cycle) où FCM/PTM déclenche l'échange et où le tracé VDP1 se termine, car un tracé plus long chez l'un reporte le changement de trame.

Sonde `DEEPEEL_SAT_V1START=1` (m0boy) contre `REF_V1START` : les démarrages de tracé VDP1 ont la même cadence des deux côtés (chaque trame de 45 à 78, puis toutes les 2 trames ; ours étiqueté une trame avant la référence). Le journal de référence présente des trous (492-494, 692, 921-923) qui ressemblent à des pertes de journal, pas à une différence d'ordonnancement : la parité de l'appariement 1536-1654 ne vient donc pas d'un démarrage de tracé décalé. Reste à comparer la fin de tracé (CEF) et l'échange de tampon.

### NiGHTS 8480-8530 : démarrages de tracé VDP1 identiques à la référence (2026-12-18)

`DEEPEEL_SAT_V1START` contre `REF_V1START` sur 8560 trames : 4 554 démarrages côté référence, 4 559 côté deepeel, même cadence (une trame sur deux) à l'entrée du boss, même trame (ours étiqueté une trame avant). Phase dans la trame : constante 16 288 côté référence (échange au vblank), 15 981 à 16 376 côté deepeel (gigue de ±200 cycles sur ~480 000 par trame). Le début du tracé n'est donc pas la cause de la divergence du boss ; il reste à comparer le contenu des listes de commandes VDP1 (positions/tailles des sprites du boss) et la fin de tracé.

Capture DSY du domaine `vdp1` (512 Ko, tables de commandes et textures) à la trame 8530, référence contre deepeel : 30 773 octets diffèrent, dès la table de commandes (`+0x43`, puis `+0x61…+0xfdb`), 30 350 à 8540. Le décalage d'une trame (`--offset-b 1`) ne l'améliore pas (30 614 / 30 927). La liste de commandes est donc construite différemment par le jeu : la divergence est dans l'état du jeu (poses et positions du boss), en amont du rendu VDP1. Elle est cohérente avec une charge du niveau 2 qui finit ~2 trames plus tôt (fondu d'entrée en avance de phase, débit CD de 5200→6200 plus court de ~0,9 % chez deepeel). Le coût SH-2 de la boucle de chargement reste la piste ; les histogrammes de PC ne montrent pas de seau à coût manifestement faux.

### NiGHTS 8285-8540 : le chargement CD et la cadence VDP1 concordent, l'état du jeu diverge à 8522 (2026-12-18)

- **CD** (`DEEPEEL_SAT_CDTRACE` contre `REF_PERLOG`, ours étiqueté une trame avant) : le FAD livré par trame est identique à 1 secteur près sur 8214-8540. Le chargement du niveau 2 finit à 8284 des deux côtés (FAD 0x1826) ; un second chargement (FAD 0x220 → 0x6d4) va de ~8335 à ~8433 des deux côtés, puis plus aucune lecture jusqu'à 8540. Le débit CD n'avance donc pas le chargement ; l'hypothèse « chargement 2 trames trop tôt » n'est pas confirmée par la livraison de secteurs.
- **VDP1** : démarrages de tracé identiques (une trame sur deux) de 8516 à 8560 ; TVMD = `8101` (352×224) avant et à 8523 côté deepeel, aucun registre de mode ne change.
- **Image** : écart 0,000 % jusqu'à 8522, 2,4 % à 8523, croissance continue ensuite (3,4 % à 8525, 23 % à 8559) sans décalage temporel qui l'annule (±3).
- **WRAM** (`--baseline` à 8521) : 1 938 octets nouveaux à 8522, surtout des valeurs différant de 1 unité (tampons `+0dc0a7…+dc982`, `+34bcd…`, compteurs `+1f2f`, `+194f8`) : des grandeurs continues (positions, angles, fondu) avec un pas d'avance/retard, pas une divergence de logique discrète.

Piste restante : identifier l'écrivain de ces tampons (`+dc0a7`) et son entrée (compteur/horloge lu par le jeu : trame VDP2, `0x25FE...` compteur d'horloge SCU/WDT, timer SMPC/RTC) pour voir quelle lecture matérielle donne une valeur d'un pas différent au début de la scène du boss.

### NiGHTS : l'avance de 2 trames naît entre les trames 706 et 742 (2026-12-18)

Sonde `REF_TVMD` étendue (`vdp2.cpp` local : changements d'affichage en plus de HRES) contre `DEEPEEL_SAT_TVMD` : les changements d'affichage tombent à la même trame (deepeel étiqueté une trame avant) à 363, 493/494, 516/517, 643/644, 691/692, 705/706, puis **deepeel éteint l'écran à 739 contre 742 côté référence** (attendu 741) et le rallume à 920 contre 923 (attendu 922) : deepeel est en avance de 2 trames à partir de cet événement. Écritures de la zone `060dc0a0` : identiques (valeur et ordre) de la trame 11 à 923, premier écart à 924 (+1 sur un compteur incrémenté à chaque trame, `+dc0ae`), puis écart d'un pas dans tous les tampons ; l'image reste exacte (le jeu n'affiche qu'une trame sur deux) jusqu'au fondu du boss à 8523 où le pas d'avance devient visible. Le chargement CD entre 706 et 748 est identique (FAD `4ddf`/`4de0`, immobile après la recherche) : l'avance vient de l'exécution du jeu entre `Play` (706) et l'extinction de l'écran (742), c'est-à-dire de la **boucle de scrutation `5100` déjà décrite à la trame 706** (sortie ~62k ticks après `Play` chez Saturnus). Le boss de la trame 8523 n'est donc qu'un symptôme tardif : corriger l'écart des trames 706-742 corrigera l'avance de 2 trames et les écarts d'état en aval.

### NiGHTS 495 : la première divergence d'état est la position de la tête après Initialize CD (2026-12-18)

Remontée depuis l'écart d'écran de la trame 495 (9 %) : première écriture WRAM différente `060662c4` (0 côté référence, 4 chez nous), alimentée par la routine `060683b2` qui copie CR1..CR4 du bloc CD dans une structure (`06070ca4`). Le mot CR4 d'une réponse de statut vaut `0x190` (400) pour Saturnus et `0x96` (150) chez nous : c'est le FAD courant de la tête.

Cause : la lecture de 219 secteurs finit à FAD `0x190` (trame 384). À la trame 385 le jeu envoie `Initialize CD` (`0x0401`, reset logiciel). Saturnus (`SWReset`) ne touche que tampons, filtres et état de lecture : la tête reste à `0x190` en PAUSE et le Play suivant (trame 494) cherche de `0x190` vers `0xa6` (`refseek … CurSector=000190`, delta −234). m0boy ramenait la tête à 150 à chaque Initialize (Ymir fait de même, avec un `TODO`) : le Play de la trame 494 ne cherchait donc pas la même distance. Le matériel n'est pas tranché entre les deux oracles : le comportement Saturnus est borné au profil de référence (`seek_is_reference`), le défaut reste « tête à 150 ».

Mesure : après correctif le FAD reste `0x190` de 384 à 493 puis `0xa6` à 493 (réf : seek début 494). Les écarts d'écran 495 / 2145+ / 8523 sont à re-mesurer (watch `n28`).

### NiGHTS 756-2000 : cadence secteur, authentification et répertoire racine du profil Saturnus (2026-12-18)

Le correctif Initialize (tête conservée, statut CR1 haut = 0) n'a pas supprimé l'écart 495 (9,09 %) mais a mis en évidence une dérive de la chronologie CD : `Change Dir` (0x70) puis `Read Dir` (0x72) et `Read File` (0x74) arrivaient 5 à 6 trames trop tard (7200 à la trame 249 contre 247). Trois causes, toutes dans m0boy (`saturn_cd.c`) :

- **Cadence secteur** : `CD_SECTOR_CYCLES` valait 190 909 cycles (28,636 MHz, mode 352). NiGHTS est en 320 points (26,87 MHz) : 75 264 horloges CD = 179 161 cycles, valeur mesurée côté référence (`refper sector`, intervalle 179 161). Le pas, le rapport court (17 712 horloges) et le sondage de fin se calculent maintenant par `cd_clocks`.
- **Authentification** : la lecture du descripteur de volume (FAD 150+16) laisse la tête à `0xa6` et le répertoire racine valide (`RootDirInfoValid`, remis à zéro seulement par l'authentification ou l'éjection). Le profil Saturnus ne relit donc pas le volume au premier `Change Dir` (un seek de moins : −1,3 M de cycles).
- **Initialize** : ne remet plus le répertoire racine à zéro dans le profil Saturnus.

Résultat (watch 3000 trames) : 7200/7400 aux trames 247/247 (réf 247/247) ; trames > 5 % : 1345 → 208 ; les écarts 756-790 disparaissent, restent 495 (9,09 %) et 2145+ (27 %, puis 7-8 % pendant ~50 trames).

### NiGHTS : code région SMPC et cartouche backup du profil Saturnus (2026-12-18)

Remontée depuis la trame 515 : la routine `0607c0xx` lit l'octet d'identification de la cartouche en `0x24ffffff` ; Saturnus branche par défaut une cartouche de sauvegarde (ID `0x21`), m0boy un emplacement vide (`0xff`). Avec `DEEPEEL_SAT_CART=backup`, l'état WRAM à 515 ne diffère plus que de 2 octets.

La copie des OREG SMPC (`06064f9f`) donnait le code région : 1 chez nous, 4 côté Saturnus. NiGHTS porte `JTUE` dans l'en-tête ; m0boy prenait le premier symbole (J), Saturnus applique la préférence U, J, K, E, B, T, A, L (`DetectRegion`, `ss.cpp`). Corrigé dans `saturn_devices.c` (m0boy) : code 4 pour `JTUE`.

État mesuré (watch 9000 trames, sans cartouche) : 1019 trames > 5 %, premiers écarts 495 (9,09 %) et 2145 (27,7 %), puis 2184-2375 ; le boss diverge toujours à 8523 (2,4 % → 49,8 % à 8615). Run avec cartouche backup en cours. Le disque Windows a saturé pendant un run (watch sans sortie) : les dossiers de travail `rally-watch/n23-n43` ont été supprimés, les références `n5…n22` conservées.

### NiGHTS : l'avance de ~2 trames naît à la reprise du jeu après l'attente 385-492 (2026-12-18)

Mesures (outil, cartouche backup, profil Saturnus) :

- **WRAM identique** (DSY, zones non filtrées) de 390 à 492 ; première différence à la trame de la rafale de commandes CD. Aucune lecture de registre CD pendant l'attente : le réveil du jeu n'est pas piloté par le CD (boucle d'attente serrée en `060023f0`, ~63 000 itérations par trame).
- **Rafale de commandes CD** (`75xx`, `0400`, `6000`, … `1080`) : la séquence est la même des deux côtés, mais ours l'émet à la fin de la trame 492 (étiquette ours), Saturnus au début de la trame 494. Étiquettes décalées de 1 par convention ; en temps intra-trame l'avance réelle à la reprise est d'environ 0,2 trame (~100 k cycles), amplifiée à 1 trame ensuite par la synchro VBlank : le mot de drapeaux `06070c68` reçoit le bit `0x04` à la trame 495 (ours) contre 497 (référence).
- **TVMD** : même séquence des deux côtés (affichage 105, coupure 361-363, passage `HRESO` 0→1 avec affichage coupé en 493 ours / 494 réf., coupure 516 / 517) ; l'ordre relatif rafale CD / écriture TVMD est inversé (ours : rafale puis TVMD, réf. : TVMD puis rafale).
- Saturnus applique `HRes`/`VRes` immédiatement à l'écriture de TVMD (`vdp2.cpp`, après `Update`), sans remise à zéro particulière ; pas de reset de résolution à copier.
- Pistes éliminées : la cartouche backup (1015 trames > 5 % contre 1019), les entrées du film (aucun changement entre 136 et 492), le code région (corrigé, 208 → 4 trames > 5 % sur 3000).

À faire : identifier ce qui termine la boucle `060023f0` (drapeau posé par une interruption) et comparer son instant avec Saturnus.

### NiGHTS : CKCHG fidèle (délai, resets) et horloge du bloc CD (2026-12-19)

**Cause de l'avance de ~0,2 trame après l'attente 385-492.** La commande SMPC CKCHG352
(BIOS réel, trame 490) attend trois fronts VBlank-in puis applique le diviseur d'horloge
et envoie le NMI au maître au `SMPC_StartFrame` suivant (Saturnus `smpc.cpp`). m0boy
livrait le NMI au troisième VBlank-in (`next_vblank + 2 * trame`), soit ~70-90k cycles trop
tôt ; MSHON (`cmd=00`) tombait donc à la trame 492 au lieu de 493 (réf. 494). Le délai est
désormais « premier début de trame après le troisième VBlank-in » (émise en zone active :
`+2` trames, en VBlank : `+3`). MSHON : ours trame 493 phase 11, réf. 494 phase 51.
Ce n'est pas une rustine NiGHTS : c'est le comportement de la commande (hypothèse de
l'utilisateur sur le changement de résolution confirmée).

**Resets de CKCHG (fidélité matériel).** Saturnus remet à zéro SOUND, VDP1, VDP2 et SCU
(`SOUND_Reset, VDP1::Reset, VDP2::Reset, SCU_Reset`) à l'émission de la commande. m0boy
remet maintenant TVMD, RAMCTL, BGON à 0, vide les interruptions en attente et IMS=$BFFF.
Effet mesuré neutre sur le nombre de trames >5 % ; conservé car c'est le comportement
documenté du matériel et de Saturnus.

**Horloge du bloc CD.** Le bloc CD a sa propre horloge (11,2896 MHz) : à CKCHG les délais
restants (secteur, seek, rapports, HIRQ différé…) sont un temps fixe. m0boy les stockait en
cycles SH-2 sans les remettre à l'échelle quand l'horloge passe de 320 à 352 points
(`saturn_cd_clock_changed`, facteur 65/61) ; le premier CSCT du jeu arrivait ~8,7k cycles
trop tôt (HIRQ 0bc5 à la trame 496 phase 63777, réf. 72432). Avec la mise à l'échelle :
**trames >5 % sur 3000 : 1359 → 232** (zone 755-2000 propre ; restent 495, 2150,
2187-2375, 2383-2432…). Piste suivante : ces zones, puis le boss (8523).

**Audit des commits DeepSeek (m0boy, 50 commits du 12 au 16 déc.).** Les constantes
« mesurées sur NiGHTS » ont été cherchées dans le code actuel : la phase SF 388268
(`acced11`) est remplacée par le modèle INTBACK (`77fb3a5`), `SPRITE_DRAW_CYCLES`
16250 (`2659320`) par la marche de liste VDP1 (`15a2800`) ; il reste `SPIN_START_DELAY`
(opt-in `DEEPEEL_SAT_SPIN`), le modèle de seek « référence » (réservé aux films, le défaut
est le manuel Sega) et le profil SH-2 compilé (`SAT_COMPAT_PROFILE`). Les tunings précédents
du CD ont pu compenser l'avance de CKCHG : à re-vérifier si un écart CD réapparaît.
Hors audit encore : `fa33d58` (cache/bus, DLYIDIF), `58dd880` (HIRQ différé).

### NiGHTS : la rotation du lecteur manque pendant l'attente (2026-12-19)

**Constat (watch 9000 trames après CKCHG + horloge CD).** Trames >5 % : 995 sur 9000.
L'écart d'image est de 0,00 % jusqu'à ~2140, puis reste à 2,5-5 % en permanence (avec des
pics à 10-20 %) : une trame d'avance logique persistante. Boss : 8523 2,4 %, 8531 5,9 %,
inchangé. L'état WRAM diverge très peu dès 1000 (30 octets, flag `06070c93` : ref 0, ours 1),
1078 octets à 1500, 162 à 2000, puis le bloc `06002000-060031e7` (~4,5 Ko, chargement) diffère
entre 2010 et 2011 et tout se décale.

**Cause candidate.** Pendant l'attente (BIOS 486-500), Saturnus émet un rapport périodique
SCDQ à chaque tick de secteur de la tête qui tourne (~179k cycles en 320 points, ~191k en
352, soit 3 par trame). m0boy n'en émet qu'un par trame (période idle 187065 coups d'horloge CD
≈ 474k cycles) : le modèle `DEEPEEL_SAT_SPIN=1` (tick de secteur tant que la tête est en
pause) est désactivé par défaut. Sonde ajoutée : `DEEPEEL_SAT_PERLOG=1` (jumelle de
`REF_PERLOG` : `refper report f= t= rr=`).

**Test du modèle SPIN (2026-12-19) et correction.** Le premier essai donnait 1329 trames >5 % sur
3000 : la phase du premier tick de secteur était décalée de ~17,2k cycles. `SPIN_START_DELAY`
(11158547 cycles) avait été mesurée avant les corrections de CKCHG et d'horloge CD. Elle est
maintenant exprimée en coups d'horloge CD (`SPIN_START_CLOCKS` = 4680381, soit 11141330 cycles
à 320 points) donc elle suit l'horloge points. Résultat :

| Watch NiGHTS | trames >5 % | écart moyen après 2145 |
|---|---|---|
| sans rotation (CKCHG + horloge CD) | 232 / 3000 ; 995 / 9000 | 2,5-5 % |
| rotation, phase corrigée | **1 / 3000 ; 42 / 9000** | **0,065 %** |

La rotation est un comportement matériel de Saturnus (tick de secteur tant que la tête tourne,
trois rapports SCDQ par trame) : elle est active par défaut (`DEEPEEL_SAT_SPIN=0` la coupe). Le
périodique lent d'une par trame compensait à tort l'absence de rotation, ce qui produisait la
trame d'avance logique persistante. Il reste, sur 9000 trames : 495, 8531 et 8541-8611 (boss,
2,4 % dès 8523).

## NiGHTS : entrée du boss, un fondu écrit une trame trop tard (2026-12-19)

Après la rotation de lecteur (voir plus haut), 42 trames sur 9000 dépassent 5 % : 495 (fondu du titre) et 8531, 8541-8611 (le boss). Le niveau 1 (495..8480) est à 0,00 % d'écart.

- Sonde ref `REF_V2REG=1` (dans `ref/waterbox/ss/vdp2.cpp`, `RegsWrite`) : `refv2 f= A= v= t=`, toutes les écritures 16 bits des registres VDP2. Côté ours : `DEEPEEL_SAT_V2W=LO:HI` (octets). Le comparateur apparie `(registre, valeur)` dans l'ordre et mesure le décalage en cycles.
- Le fondu d'entrée du boss (COSL 0x112, COAR/COAG/COAB 0x114/0x116/0x118 de 0x10 à 0xff) est écrit **une trame plus tard** chez nous : la première écriture arrive ≈ 146 k cycles après celle de la ref, donc après le VBlank suivant.
- Le décalage entre ours et ref est nul (< 20 k cycles) de la trame 2011 à 8481 sur toutes les écritures des registres 0x00-0x30, puis **+150 889 cycles** à l'écriture BGON de la trame 8482. La commande CD `0x48` de la trame 8481 est déjà émise 150 k cycles plus tard chez nous (phase 468 777 contre 318 304) : le retard naît donc avant, pendant l'attente CD qui précède le chargement du boss.
- Le cadencement des rapports périodiques (SCDQ ≈ 2,5 par trame, période ≈ 190,9 k cycles) est identique des deux côtés ; seule la phase diffère.

Ces nombres sont des observations de l'outil, pas des mesures de matériel. Piste en cours : comparer les commandes CD non périodiques (`REF_CDLOG` ↔ `DEEPEEL_SAT_CDCMD`) entre 8215 et 8481 pour trouver la première dont l'écart bascule à +150 k.

## NiGHTS : le pic de la trame 495 était l'effacement VDP1 (2026-12-19)

Le titre passe de 320 à 352 points à la trame 493 (TVMD `0x8101` écrit la même trame des deux côtés). À 495 Saturnus
affichait une bande blanche de 32 colonnes à droite (5,0 %), nous du noir. Les registres VDP2 étaient identiques ; la
sonde `REF_FBLINE` (ligne de framebuffer VDP1 lue par le rendu) montre `0xFFFF` aux colonnes ≥ 320 des deux buffers
chez Saturnus, depuis la mise sous tension.

Deux écarts de fidélité, corrigés dans m0boy (`4da504e`) :

- **Effacement** : nous remplissions les 256 Ko entiers avec EWDR à chaque échange (VBE) et remettions le buffer de
  dessin à zéro à chaque `StartDrawing`. Saturnus (`vdp1.cpp`) n'efface que la fenêtre EWLR/EWRR (X en unités de
  8 points, au moins 8 mots par ligne), verrouillée à l'échange précédent, sur le buffer affiché une fois lu
  (mode 1 cycle, ou manuel avec FCT=0), ou à la fin du VBlank avec TVMR.VBE. Les mots hors fenêtre gardent leur contenu.
  Aucun effacement au démarrage du dessin.
- **État initial** : VRAM VDP1 en motif `0x8000` (1 mot sur 16) / `0x5555` / `0xAAAA`, deux framebuffers à `0xFFFF`.
  C'est le choix de Mednafen/Saturnus, non mesuré sur matériel ; il est dans m0boy car la bande blanche en dépend.

Résultat (watch 3000 trames, Vulkan) : 495 passe de 5,0 % à 0,000 % ; rien d'autre ne bouge au-delà de ~1 % (2735-2739
à 1,2 %, 1006 flottant). Sondes : `DEEPEEL_SAT_V1ERASE=1` et `REF_V1ERASE=1` (paramètres d'effacement à chaque
échange), `REF_FBLINE=N` (ligne 100 du framebuffer lu par Saturnus à partir de la trame N), `DEEPEEL_SAT_V2W` prend une
base 0 : écrire `0x100:0x11f`.

Le non-déterminisme du rendu Vulkan (une trame >5 % autour de 1000, 998 à 1016 selon le run) précède ces changements ;
le rendu logiciel est reproductible (trame 141 à 14 %).

## NiGHTS boss : où le chargement CD diverge (2026-12-19, en cours)

Observations du watch 8620 trames (Vulkan, BIOS réel). Le boss n'est pas encore synchrone : 3-9 % à 8525-8540, ~51 % à 8611.

- Le niveau 1 reste à 0,00 % jusqu'à ~8480 ; le fondu d'entrée du boss (8493-8509) et le boss (≥ 8523) divergent.
- **Flux de secteurs** (`REF_PERLOG=1` ↔ `SATURN_CD_SECTORS=1`) : fin de lecture 0x1826 à 8283 chez nous, saut vers le chargement du boss (fad 0x220) à 8336 chez Saturnus, 8335-8337 chez nous. Les secteurs concordent à ±3k cycles jusqu'à 0x62b (trame 8350). Ensuite Saturnus garde un secteur un tick de plus (pré-tampon plein : `refper sector` répété au même fad), puis reste huit ticks sur 0x640 ; à 0x643 nous avons 294k cycles de retard, constants jusqu'à 8417.
- **Commandes CD du jeu** (`REF_CDLOG=1` ↔ `DEEPEEL_SAT_CDCMD=1`, filtrer par trame, ce journal est très volumineux) : la suite de commandes de configuration (0x48, 0x44, 0x42, 0x46, 0x50, 0x30, 0x10) se retrouve des deux côtés avec les mêmes valeurs, mais chez Saturnus elle arrive environ un tick de rapport (~190-220k cycles) plus tard que chez nous (8333 vs 8332, 8341 vs 8340, 8363 vs 8362, 8367 vs 8365). Le jeu réagit donc plus tard à l'évènement CD côté Saturnus ; piste : `REPORT_SECTOR_DELAY` (le rapport périodique qui suit un secteur) ou l'instant de levée de CSCT/SCDQ. Non vérifiée.
- Écritures HIRQ=0xFBFF (acquittement SCDQ) : 69 chez Saturnus contre 66 chez nous sur 8300-8399.
- Le watch apparie les trames avec un décalage de ±3 (`frame pairing … shifted`) : 8213 (−3) et 8525 (−1) autour du boss.
- Outils : `DEEPEEL_SAT_PERLOG`/`REF_PERLOG`, `SATURN_CD_SECTORS`, `SATURN_CD_TRACE2`, `DEEPEEL_SAT_CDCMD`/`REF_CDLOG` (le journal de référence est écrasé à chaque run : le copier). Les phases (`phase` chez nous, `t` chez Saturnus) ne sont pas dans la même échelle : comparer des écarts, pas des valeurs absolues.

Limites : alignement approximatif des deux journaux, journal de référence lacunaire entre 5500 et 8000 sur un run précédent.

## NiGHTS boss : fin de lecture CD, ce qui est mesuré et ce qui est écarté (2026-12-19)

Observations de l'outil (pas des mesures matérielles), trames 8330-8350, sondes `refper sector/pend` (maintenant
avec `free=`/`held=`) et `cdcmd`/`cdw` ; les étiquettes de trame du côté Saturnus sont décalées de +1 pour `cdw` et
les sondes de secteur, et **la longueur des trames diffère entre les deux côtés** : une comparaison par
`trame * 478700 + phase` n'est pas fiable (elle donnait un faux décalage constant de 187,6k cycles).

- **Mesure relative à la commande Play (`1080`)** : le flux de secteurs de m0boy et celui de Saturnus coïncident
  (secteur 0x221 livré 1 619 000 cycles après le Play des deux côtés, 0x226 à 2 573 500) ; le temps de seek de
  référence (256000 + 4 secteurs + course) est donc exact, pipeline de lecture compris. Les rafales de
  configuration (`4800`, `4401`, `4200`, `4603`…) suivantes concordent à 5-7k cycles près, toujours relativement
  au Play.
- **Saturnus tient le secteur de fin** : à chaque tick de secteur il relit le même secteur (0x226 sur 7 ticks,
  0x640 sur 8) tant que le jeu n'a pas émis son seek. PEND tombe 235,9k cycles après le tick qui livre le dernier
  secteur (17712 + 75264 horloges CD). Le modèle de m0boy (17712 + 2×187065 horloges) place PEND ~758k cycles
  après la livraison, soit ~520k plus tard.
- **Écart de comportement du jeu après PEND** : Saturnus voit un `5000` isolé 0,66 M cycles après PEND puis la
  rafale de configuration ; m0boy émet un `11ff` (seek-pause) puis la rafale, et Saturnus n'émet son `11ff` que
  30 trames plus tard. Cause non établie : les deux ont la même suite de commandes ensuite, au timing relatif près.
- **Essais écartés** (régression nette, revenus au modèle d'origine) :
  1. PEND à 2 périodes de secteur après la dernière livraison : 240 trames >1 % avant 5487, 42-46 % à 997-999.
  2. PEND à 1 période (valeur de Saturnus) : 3000 trames correctes mais 440 trames >1 % sur 8620 (15,6 % à 3226),
     boss toujours ~50 %.
  3. PEND à 1 période + première livraison retardée d'un tick après le seek : régression dès la trame 755 (>15 %).
  Le modèle d'origine (DeepSeek, `58dd880`) tient donc les 8k premières trames pour des raisons qui ne sont pas
  « PEND trop long compense un flux en avance » (le flux est exact) : le retard de PEND masque autre chose
  (statut lu par le jeu pendant la fenêtre BUSY/PAUSE ?). À examiner avec la valeur de statut lue (CR1 haut) autour
  de PEND, côté jeu : même fonction (`pc=060683a2 pr=0606831e`) qui écrit `5000` chez Saturnus et `11ff` chez nous.

Complément (même jour) : la séquence de commandes du jeu `5100,5200,5300,6100,0600,6200` (une routine par secteur
livré pendant le chargement) se rejoue chez Saturnus aux ticks 8335.209, 8335.400, 8336.112, 8336.303, puis plus
rien jusqu'à 8339.340 (le `5000` isolé) ; m0boy la joue à 8335.187, 8335.213, 8335.404, 8336.117, puis seulement
à 8338.457. Le jeu réagit donc au nombre de secteurs livrés / au contenu du tampon, et les deux côtés arrêtent la
routine à des secteurs différents (un tick d'écart, 0x223 chez Saturnus). C'est le premier écart de comportement du jeu
observé avant PEND ; à relier au `free=` du tampon (199 → 198 à 0x225 chez Saturnus, à 0x226 chez nous) : le
secteur qui sert de seuil au jeu n'est pas le même. Piste suivante : lire le nombre de secteurs signalé par la
commande `51xx` côté jeu (CR2-CR4 de la réponse) à chaque tick des deux côtés.

Lectures HIRQ du jeu (`cdrr`, trames 8335-8338) : le bit CSCT est vu pour la première fois à 8335.184 chez nous et
à 8335.207 chez Saturnus (22,8k cycles d'écart seulement), alors que notre premier secteur est livré ~187k cycles plus
tôt (à la fin du seek) : le jeu, qui ne scrute qu'après une attente alignée sur la trame, voit donc **deux** secteurs
livrés chez nous là où Saturnus n'en a livré qu'un, et sa routine `5100…6200` (une par secteur vu) s'épuise un tick
plus tôt. Piège de mesure : `t` (Saturnus, `SH7095_mem_timestamp`) et `video_phase` (nous) ne sont pas la même
horloge ; seuls les écarts relatifs à un évènement commun (Play, vblank) sont exploitables. Reste à établir pourquoi
le Play part ~187k plus tôt chez nous (attente du jeu avant 8330 : 5100 en 1:1 mais avec ce décalage constant).

## Horloge absolue commune, premières mesures (2026-12-19)

Instruments : `cy=` (maître `state.cycles`) sur les sondes `cdcmd`, `refper sector` et `refper pend` de m0boy ;
`abs=` (somme des `end_ts` de trame rebasés + `SH7095_mem_timestamp`) sur `cdw`, `refper sector` et `refper pend` de
Saturnus (instrumentation locale, hors dépôt). Les deux horloges ont la même origine : au début du film, les commandes CD
appariées (`7500`, `e100`, `7300`, `6300`) sont à −15,6k cycles constants. Observations de l'outil, pas du matériel.

- **Longueur de trame** : nous 478 660 (263 × 1820) ; Saturnus ≈ 478 816 en moyenne sur les trames 494-1979
  (≈ +156 cycles par trame, +0,03 %). Cause non établie (trames de 264 lignes ponctuelles, ou débordement par
  instruction). Écart cumulé sur 1500 trames : ≈ 250k cycles, soit plus d'une période de secteur.
- **Premier écart de commande CD en temps absolu** : après `0401` (trame 384, +26k) la commande suivante (`7500`,
  trame 493 chez nous, 494 chez Saturnus) arrive à +281k ; à 235M cycles (début des rafales 4800/4401) l'écart est
  ≈ +742k, soit une trame de plus : l'avance naît avant la trame 500, donc bien avant le boss (le « 495 » connu).
- **Boss (trame 8332-8339)** : Play `1080` chez nous 3 973 700 256, Saturnus 3 974 160 118 (nous 460k plus tôt) ; PEND
  chez nous 3 977 031 953, Saturnus 3 976 969 519 (62k d'écart). En temps absolu, notre PEND tardif (modèle
  17712 + 2 × 187065 horloges CD) **compense** l'avance de 460k de la commande Play : le modèle de fin de lecture n'est
  pas « faux » isolément, il masque l'avance accumulée depuis ~trame 500.
- **Essai écarté** (EXP2 : PEND = 17712 + 1 période) : 27,7 % dès la trame 2145 sur 3300 trames (la référence 0-0,7 %
  tenait jusque-là), annulé. Conclusion : corriger le PEND seul est inutile tant que l'avance d'horloge n'est pas
  supprimée à sa source (longueur de trame 156 cycles/trame plus courte et saut d'une trame vers 493-520).

Sonde `REF_FRLOG` (locale) : `end_ts` de fin de trame de Saturnus. Ce n'est pas une longueur de trame régulière : 449 202-449 206
(la trame se termine à la ligne 254) pour la plupart, 478 660 pour d'autres ; les découpages diffèrent des nôtres (478 660
fixes), seule la somme est comparable. Reste à établir pourquoi la somme de Saturnus dépasse la nôtre de ≈ 156 cycles/trame
(restes d'`end_ts` non reportés ? trames plus longues lors des changements de mode ?) avant de conclure que c'est une
différence matérielle et non un artefact de la sonde.

## Trame longue du changement 320 → 352 points (2026-12-19)

Cause de l'avance d'une trame vers 491-495 : la commande SMPC `CKCHG352/320` appelle `VDP2::Reset` chez Saturnus, qui remet
`VCounter` à 0 (la phase horizontale continue). La trame en cours est donc allongée des lignes déjà écoulées : sonde
`REF_FRLOG` = 737 855 cycles (≈ 405 lignes) au lieu de 449 204. m0boy ne remettait pas la phase verticale : toutes ses
trames faisaient 449 204. Correctif (fidélité matérielle, dans m0boy, `DEEPEEL_SAT_NOVRESET=1` pour comparer) :
`video_phase %= line_cycles` à l'exécution de la commande. Trame longue chez nous : 744 688 (reste +6,8k, ≈ 3,7 lignes :
le reset de Saturnus a lieu à l'exécution de la commande après son délai de dispatch, le nôtre à l'écriture de COMREG).
Watch 8620 trames : 67 trames > 1 % au total (aucune entre 3300 et 4900 hors 1-1,5 %) ; le boss reste à 2,4 % à 8523 puis
≈ 50 % à 8600-8615 : la cause du boss n'est donc pas (seulement) celle-ci.

## Fin de lecture CD : modèle de ticks Saturnus, essais rejetés (2026-12-19)

Sondes ajoutées (twin ours/référence) : `cdrr` avec `cy=`/`abs=`, `refper busy`, `refper sector … seekend`, `ourseek`
(`DEEPEEL_SAT_PERLOG`) ; `refseek` côté référence. Le correctif `Abort File` (EFLS levé par le passage du thread CD,
≈ 860 cycles après la commande) est committé dans m0boy.

**Modèle Drive_Run de Saturnus.** Chaque tick PLAY livre le secteur retenu (CSCT), lit le suivant et arme le compteur
périodique à 17 712 horloges CD (le rechargement 187 065 n'est jamais atteint tant que le lecteur tique). Le secteur de fin
est lu mais pas livré ; chaque rapport périodique incrémente le compteur de fin : BUSY dès le rapport 1, PEND + PAUSE au
rapport 3. PEND tombe donc à 17 712 horloges + 2 ticks après la dernière livraison (+426,7k cycles, données) — chez nous
le modèle courant donne le même PEND à ±16k près (l'écart est l'origine d'horloge, voir plus bas) pour les lectures
courtes de NiGHTS (6 secteurs, 223,6M ; 12 secteurs, 230,1M).

**Essais, rejetés (A/B sur 1560 trames, tout l'ancien = propre).**
- `end_pause = 17 712 + 2 ticks` (au lieu de 2 × 187 065) : écran cassé dès la trame 1508 (75 %).
- Rapport périodique BUSY émis dans le même bloc que la détection de fin (ordre Saturnus : fin puis MakeReport) : cassé
  dès 755 (16 %).
Les deux sont plus proches de Saturnus en relatif mais cassent le déroulement du jeu : le jeu boucle sur le statut
périodique et la décision (« rapport reçu pendant une commande en cours → perdu ») dépend de la phase au cycle près.
Mesure : les réveils de la boucle 5200/5300/6100/0600/6200 du jeu (lecture a6..af, 225-226M) sont espacés de 242,8k chez
Saturnus et 245,5k chez nous (−0,7k par itération des deux côtés) : nous dérivons de ≈ 2,7k par itération, cumulés
14k sur 4 itérations, ce qui fait tomber le rapport de 226,10M pendant un groupe de commandes (rapport perdu, statut
0080 au lieu de 2080, le jeu enchaîne 4800 avant le PEND). Le jeu attend sur une boucle d'attente non CD : l'écart de
2,7k/itération est un écart de temps CPU/bus dans cette boucle, pas du modèle CD ; à trouver avant de retenter le modèle
de fin ci-dessus.

**Origine d'horloge.** Écart constant ours−réf = +15,7k cycles dès 166M (commande 7300 : 166 594 525 réf, 166 610 202
nous) ; les périodes de polling 5100 sont identiques (4392 / 4396). Ce décalage n'est donc pas du jeu mais de l'origine
`abs` de la sonde : à retrancher pour comparer des dates absolues.

**Comptage d'instructions (sondes `REF_ICOUNT` / `DEEPEEL_SAT_ICOUNT`, 2026-12-19).** Avant la trame 481 le maître exécute le
même nombre de pas par trame (256 875 contre 256 880 ± 5) : le chemin d'exécution du jeu est identique. Après 493
(jeu en cours de niveau) Saturnus compte ≈ 253k pas maître + 119,7k esclave, nous ≈ 229k + 89,7k : la granularité d'un « pas »
diffère (attentes bus/cache comptées à part chez Saturnus), la comparaison par pas n'est pas exploitable ; les traces
instruction par instruction ne se calent pas non plus (pas de séquence commune de 40 PC). La suite doit comparer des
durées en cycles par région de code ancrée sur un PC (p. ex. entrée/sortie de `0x06050850`), pas des comptes de pas.

### Comparaison d'états : ce que l'oracle permet et ne permet pas (2026-12-19)

- **Saturnus n'a pas de sérialisation d'état** dans la variante waterbox locale : `ss.cpp` met
  `StateAction` à `NULL` et ne contient aucune déclaration `SFORMAT`. On ne peut ni la sauvegarder
  ni la charger champ par champ ; un état commun avec m0boy demande d'extraire à la main chaque
  variable (deux SH-2 et leur cache, SCU, SMPC, VDP1/VDP2, bloc CD, SCSP, 68k, ordonnanceur et
  horodatages) puis d'écrire le chemin inverse côté m0boy.
- **`desync run` ne produit pas de DSY3 Saturnus** : sans `--watch`, la « source » est BizHawk (qui
  échoue ici, `bizhawk_dsy exited 1`) et `--reference-producer` n'est pris en compte que par le watch,
  qui compare les écrans. Il n'existe donc pas aujourd'hui de comparaison de domaines (registres,
  horloges) entre m0boy et Saturnus ; les sondes `ourfr`/`refper`/`INSTR`/`PCSPAN`/`ICOUNT` en tiennent lieu.
- **Correction (même jour) : le DSY3 de Saturnus existe déjà.** Le mode `--watch` avec
  `--reference-producer` écrit `$TMPDIR/watch_saturn.satref.dsy` (domaines wram, lram, vram, cram,
  vdp1, sound, via `desync ingest`). Notre DSY3 vient d'un `desync run --out` sans watch
  (`m0boy.dsy`, la partie BizHawk échoue sans importance). Les deux se comparent directement :
  `deepeel desync m0boy.dsy watch_saturn.satref.dsy --domain wram --from 400 --ignore wram:1c00-2900`.
  Les numéros de trame des deux DSY3 sont déjà alignés (un décalage de +2 en ajoute 1 200 octets d'écart).
- **Première divergence de la RAM de travail haute (observation de l'outil, 900 trames)** : hors pile et zone
  de travail (`+1c00-2900`), les 400 premières trames sont identiques ; à la trame 495 (changement de
  scène), 7 octets diffèrent à `0x060662c1-0x060662cf` (notre côté `02 ff ff`, Saturnus `41 01 01 … a6`,
  qui ressemble à un rapport Q de sous-code : contrôle `41`, piste 1, index 1), puis 1 octet à
  `0x06066593` à la trame 496 (notre côté `01`, Saturnus `00`). Ces adresses sont l'état du module CD du
  jeu (`0x06066284` et suivantes) : la divergence persistante la plus précoce est donc dans la lecture des
  rapports CD, pas dans le calcul. Piste : repérer qui écrit ces octets (journal d'écritures des deux côtés)
  et comparer à l'instant du rapport périodique et de son contenu à la trame 495.

### Sonde d'écriture sur l'état CD du jeu, trames 493-499 (2026-12-19)

Sondes `DEEPEEL_SAT_WATCHW=60662c0:10` (nôtre) et `REF_WATCHW=60662c0:10` (Saturnus), même run de 500 trames.
Observations de l'outil :
- Les séquences d'écritures du rapport CD (`0x060662c4`, `c8-cc`, `c0`) sont **identiques** des deux côtés
  (mêmes PC, mêmes valeurs, même ordre) : le jeu ne reçoit pas un rapport différent. L'écart d'octets de la trame 495
  est donc une **phase de boucle** au moment de la capture, pas une donnée fausse.
- Écritures dans la plage par trame : Saturnus 1308 de façon stable (trames 495, 496, 499, 500) ; nous 1303, 1301,
  1285, 1308, 1303 (trames 494-498). La boucle de scrutation du module CD fait donc jusqu'à 23 itérations
  (≈ 365 cycles chacune, ≈ 8 000 cycles) de moins par trame chez nous, en moyenne ≈ 2 800 cycles : c'est la même
  dérive que la boucle d'attente de calcul (≈ 2,7 k cycles) trouvée avant.
- Conclusion : un travail de ≈ 2-8 k cycles par trame, irrégulier, existe chez nous et pas chez Saturnus
  (gestionnaire d'IRQ, tick CD ou DMA SCU facturé en plus). Prochaine mesure : compter les cycles passés
  hors de cette boucle (PC hors `0x0606e5xx-0x0606fdxx`) par trame des deux côtés pour isoler le gestionnaire concerné.

**Correctif de la mesure précédente (même jour).** Échantillonnage du PC maître toutes les 200 cycles sur une trame
entière (`DEEPEEL_SAT_PCSPAN=495:0:500000:200` côté nôtre, `REF_PCSPAN=496:0:500000:200` côté Saturnus ; 2364 contre
2366 échantillons) : le temps total est le même, mais la répartition par tranche de 256 octets de PC diffère par
paquets de ≈ 27 échantillons (≈ 5 400 cycles) : nous exécutons dans cette trame des routines (`0x606c1xx`,
`0x606b3xx`, `0x606e5xx`) que Saturnus n'exécute pas, et inversement (`0x606b6xx`, `0x606ce`/`ea`/`fc`). Ce n'est donc **pas** un
surcoût par instruction mais un **ordonnancement différent des tâches du jeu d'une trame à l'autre** : le travail
est le même sur plusieurs trames, mais décalé. Les 2-8 k cycles « perdus » de la boucle de scrutation sont ces tâches.
Conséquence : la comparaison trame à trame est inadaptée ; il faut comparer le **cumul sur N trames** (itérations de la
boucle et tâches `0x606c1xx`/`0x606b3xx` sur 20 trames) pour savoir si le travail total diverge, et repérer la première
trame où l'ordre des tâches change. Non réalisé ; aucune correction de fidélité n'en découle encore.

### Cumul de la boucle CD sur 40 trames et trame 497 de Saturnus (2026-12-19)

Observations de l'outil (écritures de `0x060662c4` par trame, journaux de commandes CD, échantillonnage de PC) :
- Le **cumul** des itérations de la boucle de scrutation CD n'a pas de dérive : l'écart (nôtre − Saturnus) oscille et
  revient à ≈ 0 (−3, −4 aux trames 511, 528, 533) ; le travail total est le même, seule sa répartition entre trames change.
- Les **séquences de commandes CD** (7500, 0400, 6000, 0600 … 1080 puis 5100/5200/5300/6100/0600/6200 …) sont
  identiques et à ≈ 30 cycles près de l'une à l'autre dans un même groupe ; le groupe suivant démarre ≈ 3 k cycles
  plus tard chez nous (la dérive déjà notée), jamais d'ordre différent.
- À partir de la trame 497 de Saturnus (496 chez nous), nous passons **une trame en avance** : Saturnus n'y fait que 77
  itérations de scrutation (contre 325), et exécute dès t ≈ 48 k une chaîne de tâches variées (`0x606b6xx`, `0x606c0xx`,
  `0x606cfxx`, `0x606d2xx`) que nous n'exécutons pas à cette trame (nous restons dans une boucle périodique à 7 PC
  de `0x606e654` à `0x606f23c`). Chez nous cette chaîne a eu lieu à la trame précédente. Le jeu déclenche donc cette
  tâche (probablement le traitement d'un secteur ou d'un module chargé) **une trame plus tôt chez nous** ; la même
  trame d'avance est celle du boss, à échelle réduite.
- Prochaine étape : identifier l'évènement qui déclenche cette chaîne (lecture de flag CD/SCU dans les PC
  `0x606b6xx`, `0x606c0xx`) et comparer l'instant (cycle absolu) où il passe à 1 des deux côtés.

### Comparaison wram trame par trame, démarrage (2026-12-19)

`deepeel desync m0boy.dsy watch_saturn.satref.dsy --domain wram --ignore wram:1c00-2900 --ignore wram:662c0-662d0`
(498 trames, observations de l'outil) :
- Trame 44 : 2 octets à `0x060003a4-5` (`0be0` chez nous, `0fe1` chez Saturnus), le bit `0x0400` de HIRQ (SCDQ) vu
  ou non par le BIOS à l'instant de la capture.
- Trame 46 : 2247 octets à `0x06010002-0x060117a4` nuls chez nous, remplis chez Saturnus. Les écritures de ces
  données sont pourtant **identiques en motif et en espacement** des deux côtés (premières écritures non nulles
  `0x06010002 <- a0`, `0x06010006 <- 10`, `0x0601000a <- 14`, `0x0601000b <- e2` à +152 et +368 cycles dans les deux
  journaux, mêmes PC `0x1fe4/0x1fe8`). Chez nous elles tombent à la phase 76 k de la trame 46 (début de trame à
  20 663 398 cycles, trame de 449 190 cycles) ; chez Saturnus à t = 324 820. Les deux numérotations de trame ne
  coupent donc pas au même instant vidéo, et une capture de trame à trame compare des états pris à des phases
  différentes : l'écart de la trame 46 est de la phase de capture, pas de la donnée.
- Conséquence pour la méthode : la comparaison de DSY3 par trame n'est probante que si les deux producteurs capturent à
  la même phase vidéo ; sinon seuls les écarts qui persistent plus de quelques trames comptent (`--persist N`).
  Prochaine étape : utiliser `--persist` pour trouver le premier écart persistant de wram.


## 2026-12-19 — registres VDP2 de Saturnus et journaux d'événements 20-480

- L'oracle Saturnus émet `vdp2reg` (accesseur `ref_vdp2_rawregs`). Hors champs volatils (`--ignore vdp2reg:4-b`), les registres VDP2 de
  nos deux captures sont **identiques de la trame 1 à 490** ; la première différence est `TVMD.DISP` 0→1 à la trame 491 (Saturnus l'a une trame avant).
- Journaux `irq,dma,cdcmd` des deux côtés sur 20-480 : 847 IRQ du maître appariées, mêmes vecteurs et mêmes pc, décalage d'horloge **constant** de
  15 675 ticks, même phase de frontière de trame par rapport à la VBlank-IN. Les machines sont donc en phase ; les numéros de trame du journal de
  Saturnus sont décalés d'une unité. L'écriture `TVMD=8101` tombe dans la même trame des deux côtés (10 020 contre 17 047 ticks après le début de trame).
- Conclusion provisoire : le pic de 495 relève de la **phase de capture/numérotation** (cf. entrée du 2026-12-1x ci-dessus), pas d'un compte de
  VBlank différent ; une première lecture inverse (tshift de mauvais signe) a été corrigée dans `docs/DESYNC.fr.md`. Reste à expliquer les 7 000 ticks
  d'écart de l'écriture `TVMD` dans le code, puis à refaire la même mesure sur 8300-8535 (journal en cours).

### 2026-12-19 — journaux d'IRQ 8300-8535 : première divergence de séquence à la trame 8514

`irq,dma,cdcmd` des deux côtés (numéros de trame de Saturnus = les nôtres +1, alignement par événement). De 8300 à 8513 : **mêmes vecteurs dans le même
ordre**, VBlank-IN décalée de 23 293 ticks constants (15 675 à la trame 480 : la phase a glissé de 7,6 k ticks en 8 000 trames). Premier écart de
séquence, trame ~8514 :

| | Saturnus | nous |
|---|---|---|
| après VBlank-OUT (0x41) | 0x4d (fin de tracé VDP1) 26 k ticks plus tard | 0x4d 144 k ticks plus tard |
| juste après la VBlank-IN suivante | 2 DMA vers `05c00000`/`05c06000` (liste de commandes VDP1, 0x582 et 0xbe2) puis 0x4b (fin DMA niveau 0) | ces DMA arrivent une trame plus tard, après cinq petits DMA de 0x20 vers `05c11d00…` |

Le jeu n'exécute donc pas le même chemin : **le délai entre le lancement du tracé VDP1 et son IRQ de fin (0x4d) diffère** (26 k contre 144 k ticks après la
VBlank-OUT). Cause à confirmer par un journal `regw` (PTMR, écriture des commandes) sur 8508-8516 : durée de tracé selon le contenu, ou instant de départ.

### 2026-12-19 — correction : ce n'est pas la durée de tracé VDP1, c'est l'état du jeu

Le journal `regw` 8508-8516 (appariement correct : trame nôtre N = trame Saturnus N−1) montre un tracé VDP1 **de même durée des deux côtés** (PTMR=2 → IRQ 0x4d :
144 347 ticks chez nous, 147 146 chez Saturnus ; le « 26 k » ci-dessus venait d'un mauvais appariement). Ce qui diffère est le **découpage de la liste de commandes**
copiée par DMA vers `05c00000` : deux DMA depuis `060dc000` et `060e2000`, dont la somme est identique (0x1824, 0x1164…) mais dont la répartition change : à 8300-8304 nous
copions 0x100 octets (8 commandes) de moins dans le premier bloc, de 8306 à 8309 les deux côtés coïncident, à 8512 l'écart est de 0x20 (une commande). Les sommes sont
égales sur les 95 premières paires : le jeu fait le même travail, l'état de jeu qui répartit les objets entre les deux listes diffère (transitoirement). Les octets de pile
`wram+0x1db0…` qui diffèrent à 8520 sont des adresses de retour (0x061d…) : de la phase, pas de la donnée. Suite : trouver la variable de répartition (relire les
écritures dans `060dc000`/`060e2000` au pc `06004dae`) et la date de sa première différence (avant 8300).

## 2026-12-19 — NiGHTS 8369 : journal memw de la copie CD

Journal `memw` (lram `0x0029f800..0x0029fe00`, trames 8360-8372) : la copie est faite par le CPU (boucle d'octets, `pc=0600722a`), pas par un DMA ; sa cadence est identique
des deux côtés (1408 écritures, ~36 ticks chacune). La différence est le moment de départ : chez nous, la séquence CD `0x52/0x53/0x61/0x06/0x62` démarre avant le VBlank-IN
et un VBlank coupe la copie (172 k ticks d'interruption) ; chez Saturnus elle démarre après le VBlank-OUT et la fin de dessin VDP1 et la copie passe d'un bloc (80 882 ticks).
Le secteur CD est donc prêt plus tôt chez nous (hypothèse à prouver : comparer l'instant de disponibilité du secteur, `cdb.cpp` `DriveCounter` contre `saturn_cd.c` `pace_acc`).

## 2026-12-19 — NiGHTS 8336 : instant de livraison des secteurs, tick de position après seek (écarté)

Journaux `REF_PERLOG` ↔ `DEEPEEL_SAT_PERLOG` d'un même watch (8420 trames, sans divergence jusqu'à 8420 au seuil 50 %). Après le seek vers le chargement du boss
(fad 0x220), Saturnus émet le secteur cible **deux fois** : un tick sans prise de tampon (`free=200`), puis le tick suivant (`free=199`) qui le stocke, 191 k cycles plus
tard. Chez nous la livraison se fait à la fin du seek : le premier secteur stocké est en avance de ~165 k cycles (~0,35 trame, ~90 lignes) sur tous les seeks de 8335 à
8358, écart constant ensuite (171 k à 0x635). Le saut vers 0x625/0x626 et vers 0x62b/0x62c montre le même motif.

Essai : ne pas livrer à la fin du seek (`stream_fill` supprimé, le tick suivant livre). Résultat : la livraison suit le motif de la référence (premier tick à `free=200`),
mais le jeu diverge dès la trame 756 (12,95 %) puis 1421 (54 %) : les seeks plus anciens (chargements des 1500 premières trames, à 0 % avant) sont calibrés avec la
livraison immédiate (`seek_time` ± `sector_cycles`, `saturn_cd.c` ~l.865). Le tick est donc **écarté** (revert dans m0boy, rien conservé). Piste suivante : retrouver pourquoi
ces seeks anciens sont justes avec la livraison immédiate (durée de seek mesurée en `refper` pour chaque PLAY, comparer seek par seek à `cdb.cpp` `DriveCounter`) et n'appliquer
le tick que si la cause est un état de la lecture (secteur déjà dans le pré-tampon), pas un décalage global.

## 2026-12-19 — Mode manette en direct pour le watch (`--live-pad`)

`deepeel desync run --watch --platform saturn --rom X.cue --bios B [--frames N] --live-pad --reference-producer ./satref` : le candidat tourne en mode joué (`saturn play`), la fenêtre
de comparaison reçoit le clavier ou la manette, et chaque trame jouée est ajoutée à un fichier de masques SAT1 partagé (`$TMPDIR/watch_saturn.live.masks`, `DEEPEEL_SAT_LIVE_MASKS`) ;
le producteur Saturnus suit ce fichier (`SATREF_LIVE`) et n'avance que lorsque la trame jouée est écrite. Limites : axes analogiques neutres, gâchettes en tout ou rien,
RTC et langue par défaut ; non essayé avec une vraie manette (aucune dans cet environnement).

## 2026-12-19 — NiGHTS 757 : le Play « pm=0xFF » de Saturnus que notre côté n'émet pas

Avec le tick de position faithful après seek (`DEEPEEL_SAT_SEEKTICK=1`, diagnostic m0boy non commité), la première divergence passe de 8336 à 756/757. Journaux `cdcmd` des deux côtés (trames de référence 706-710, nôtres +3) :

| trame réf. | commande | argument |
|---|---|---|
| 706 | `10 804ddf` | `pm=00`, fin = start+0x13b |
| 708 | `10 804ddf` | `pm=FF` (garde le secteur en attente), fin = start+0x113 |
| 710 | `11 ffffff` | Pause |

Notre côté n'émet que le premier Play (trame 709) ; ni le second Play ni la Pause n'apparaissent jusqu'à la trame 712. Côté Saturnus, après le seek, le lecteur reste « tenu » sur le FAD 4ddf (`SecPreBuf_In` vrai, rien n'est livré, free=200) de 711 à 752 : le journal `refper endmet` montre à chaque période `end=800000 start=804ddf` (condition de fin remplie car le FAD courant est sous la borne de début), donc le secteur pré-tamponné est jeté et relu à chaque tick. Notre modèle livre 4ddf au seek puis enchaîne 4de0, 4de1… (≈94 secteurs d'avance à 750).

Lecture : la cause n'est pas le seek lui-même mais la décision du jeu d'émettre le second Play (`pm=FF`) selon l'état CD (HIRQ/statut) vu entre 706 et 708. Piste suivante : journaliser les lectures `regr` HIRQ/CR côté Saturnus (le hook `regr` du producteur ne produit rien pour l'instant) et comparer l'état vu par le jeu avant ce second Play. Les paliers `SEEKTICK`/`SPINADJ` restent des diagnostics non commités.

## 2026-12-19 — NiGHTS 757 : ce que voit le jeu entre le Play et le second Play

Journaux `REF_CDRR` (lectures de registres CD côté Saturnus) et `DEEPEEL_SAT_WATCHR` (côté nôtre), cycles SH-2 après le Play (réf. trame 706, nôtre 709) :

- Les deux côtés émettent les mêmes commandes pendant 14 k cycles (`51/01`, `00`, `00`, `51/00`…) avec les mêmes résultats et le même HIRQ : le jeu scrute Get Sector Number / Get Status en boucle.
- Saturnus émet **`30 01000000` (Set CD Device Connection) à +62,6 k** après avoir effacé le bit HIRQ 6 (ESEL) ; nous ne l'émettons **jamais** (la scrutation continue). Ensuite, côté Saturnus : début de seek à +878 k, second Play `pm=FF` à +883 k, Pause à +1711 k. Au rapport périodique de +1707 k, Saturnus est encore en statut SEEK (0400, FAD 4ddf) alors que nous sommes en PLAY avec CSCT à ≈ +1669 k : notre fin de seek et première livraison arrivent ≈ 40 k cycles trop tôt.
- Les rapports SCDQ tombent à +474 k, 879 k, 1357 k, 1707 k (réf.) contre 442 k, 917 k, 1391 k, 1669 k (nôtre). `StartSeek` de Saturnus recharge `PeriodicIdleCounter` à 187065 ; `stream_begin` ne recharge pas `report_cycles`.
- V-blank IN à +31,6 k (réf.) / +32,5 k (nôtre) ; notre boucle de scrutation est ≈ 1,5 k cycles plus lente à +20 k.
- Côté jeu (WRAM nôtre à la trame 710) : la machine d'état GFS (`0606e874`, état `ctx+0x304` à 1) émet `0606f518` = commande `0x30` puis attend ESEL via `0606f046` (masque 0x40) ; c'est donc une requête de sélecteur posée par une autre routine du jeu (écrivains de l'offset `0x304` : 0601 9c26, 0601 a262, 0603 a948, 0603 cd68, 0604 79d6, 0604 e0b8, 0606 7812, 0606 df64, 0608 1a80, 0608 40ac, 0608 442c…) dont la condition n'est pas encore identifiée. Elle ne dépend ni du rapport périodique (réf. +475 k) ni des valeurs lues (identiques) : elle dépend d'un état du jeu (compteur de trame ou drapeau) qui diffère d'environ 1 k cycles entre les deux côtés.

Piste suivante : identifier l'écrivain de `ctx+0x304 = 1` qui s'exécute à +62 k côté Saturnus (journal `memw` sur `0x06070c9c`→ctx+0x304 des deux côtés), puis la condition. `SEEKTICK`/`SPINADJ` restent des diagnostics non commités.

## 2026-12-19 — Watch 8700 trames (CORRIGÉ : le combat n'était pas couvert), décision sur le seek

Watch NiGHTS 8700 trames contre Saturnus (modèle de seek commité, sans knob) : **aucun écart ≥ 5 %**, boss (8523+) compris, aucun bundle de divergence ; la règle `--dump-on-event "regw@25f80000-25f80001"` (changements de résolution) n'a rien déclenché. Les knobs `DEEPEEL_SAT_SEEKTICK` / `SPINADJ` (diagnostics jamais commités) sont retirés de m0boy : avec le tick fidèle au code de Saturnus, la divergence revenait à 756. Règle : un comportement de seek fidèle au matériel va dans m0boy, un comportement propre à Saturnus dans `cmake/m0boy-saturnus-tas-compat.patch` ; ici le modèle actuel reste.

### Correction et état réel du boss (2026-12-19, watch 10 500 trames)

Le titre ci-dessus était faux : le run de 8700 trames s'arrêtait avant le combat. Le watch de 10 500 trames contre
Saturnus (`build-nolto`, profil de compatibilité `none`) donne : première divergence réelle à la trame 8494 (4,6 %),
2-4,8 % jusqu'à 8529, 5,84 % à 8531, puis 87,8 % à 10420 (l'issue du combat diverge) ; transitoire de 26 % à 1007.
Observations de l'outil, pas du matériel.

Ce qui est établi entre 8215 et 8482 :
- le modèle de seek est identique des deux côtés (bases de `seek_start` égales : 152 290 / 156 396 / 155 460 cycles) ;
  le délai Play → premier secteur stocké l'est aussi (1 428 111 contre 1 428 144) ;
- le total de cycles d'une trame d'attente est le même (478 662 contre 478 659) ; seule l'attribution des attentes bus
  change d'un pc à l'autre ;
- la ligne de commandes CD émises par le jeu dérive (≈ −1,3 à −1,7 k cycles par trame depuis 8216, −164 k au Play de
  8333), puis les flux divergent : m0boy émet `11ff` + un `4800` supplémentaire vers 8340, Saturnus seulement vers 8370 ;
- la fin de lecture : PEND chez nous à 3 977 327 437, chez Saturnus à 3 976 969 519 (358 k plus tard), alors que BUSY
  tombe 164 k plus tôt chez nous. Les essais de rapprocher ce modèle ont déjà été rejetés (voir plus haut) : ils
  cassent des trames antérieures, donc le modèle actuel masque une dérive de temps CPU antérieure.

Non résolu : la cause de la dérive de ≈ 1,5 k cycles par trame dans les boucles d'attente du jeu. Le diff des traces
au cycle ne se cale pas (phases différentes de la boucle). Piste suivante : traces au cycle ancrées sur un même
évènement CD (Play) des deux côtés, comparer région par région.

Essai `build-satcompat` (profil `DP_SAT_COMPAT=saturnus`), watch NiGHTS contre Saturnus : bundles de divergence dès les
trames 141, 932 et 1381 (170 658 octets différents à 129-131). Ce profil est donc **pire** que `none` pour ce film ;
l'hypothèse « le patch de compatibilité ne s'applique pas en watch solo » est écartée comme cause du boss (observation
de l'outil).

### Premières différences de WRAM avant l'écart d'écran (rejeu depuis f8000, 2026-12-19)

Méthode : rejeu m0boy depuis `flight/jump/f8000.state` jusqu'à 8502 (`--replay-only --dsy-window --dsy-no-image`), puis
`deepeel desync ours.dsy watch_saturn.satref.dsy --domain wram --from 8001 --window 1 --ignore wram:1c00-2900 --persist 6
--until 8500`. Observations de l'outil :
- 59 plages persistent dès le début de la fenêtre (8001) : petits octets (1 à 6) sur une table à pas 0x20 vers
  `0x060dec79..0x060ded3b`, `0x060de479..` ; déjà présentes avant 8000, donc sans lien avec l'entrée du boss ;
- nouvelles plages dans la même famille (octets impairs d'objets de 0x20 octets, valeurs sans rapport : `ad`/`1b`,
  `2d`/`1c`) à 8081, 8085, 8101, 8103, puis des dizaines par trame à partir de 8137 : la divergence des objets
  (probablement un tirage pseudo-aléatoire ou un état d'animation) précède de plus de 400 trames l'écart d'écran de 8494 ;
- le registre sur lequel s'appuie ce tirage n'est pas identifié. Piste : journal `memw` sur `0x060de479` des deux côtés
  (règle `--dump-on-event` en écriture), remonter le pc écrivain, puis la source (horloge FRT/WDT lue par le jeu ?).

Rectificatif (même jour) : journal `memw` côté m0boy (`DEEPEEL_EVLOG_MEM=0x060dec00:0x200`, 4878 trames lues depuis le
démarrage : `--from-state` ne limite pas la fenêtre du journal en rejeu). L'objet `0x060dec78` n'est écrit qu'aux trames
3894 et 4878 (pc `0601fb32`, `0601fbf0`) : la différence de WRAM persistante vue dès 8001 vient donc d'écritures très
antérieures, sur des objets non affichés (l'écran restait à 0 % jusqu'à 8494). Ce n'est **pas** une cause établie du
boss ; l'hypothèse « tirage pseudo-aléatoire divergent avant 8081 » reste non prouvée. La première trame où une
différence de WRAM devient visible reste 8494.

### Lecture critique des « dérives d'horloge absolue » (2026-12-19)

L'horloge absolue de Saturnus est la somme des `end_ts` de trame rebasés. Si le dépassement de la dernière instruction de
chaque trame n'est pas reporté sur la suivante, cette somme excède le temps réel d'environ le dépassement moyen par trame
(≈ 156 cycles mesurés sur 494-1979). L'« avance de 460 k cycles » du Play et la dérive de −1,3 k cycles par trame des
commandes du jeu entre 8216 et 8333 peuvent donc en partie être un artefact de cette horloge, pas un écart de
comportement. Seules les mesures **relatives à un évènement commun** (Play, VBlank) font foi : relativement au Play, le
flux de secteurs, les rafales de commandes et le temps de seek concordent (voir plus haut). Ce qui diverge réellement est
la **phase du Play dans la trame** (le jeu ne scrute le CD qu'alignée sur la trame : un décalage de phase d'une fraction
de période de secteur, 191 k cycles, change le nombre de secteurs vus au premier balayage). À faire : mesurer la phase du
Play dans la trame (ligne et cycle de la ligne) des deux côtés pour chaque Play entre 8216 et 8333, en remontant à la
première lecture où elle diffère.

### Phase des rafales de commandes CD dans la trame, 8321-8331 (2026-12-19)

Mesure sur les journaux `cdcmd` (nous) et `cdw` (Saturnus) déjà capturés, rafales de commandes `5100…` appariées par leur
écart interne (61 604 contre 61 750 cycles à 8321/8323 ; 32 252 contre 32 358 à 8330/8331 : le contenu et le rythme interne
des rafales concordent). Le déphasage de la rafale dans la trame passe de 295 869 à 291 049 cycles entre 8321 et 8330, soit
environ −535 cycles par trame, avec un numéro de trame décalé de +2 puis +1 côté Saturnus. C'est une mesure relative à la
trame, donc indépendante de l'horloge absolue : le jeu de Saturnus atteint ses commandes CD plus tard dans la trame, de
façon régulière. Le code du jeu consomme donc plus de cycles par trame chez Saturnus avant d'émettre ses commandes (coût
d'accès ou d'attente par classe d'accès : VDP1/VDP2, SCU, cache), sans cause isolée à ce stade. Piste suivante : comparer le
nombre de cycles par trame consommé entre deux évènements fixes du jeu (deux écritures `5100` consécutives de rafales
distinctes) en ventilant par classe d'accès, avec la trace au cycle ancrée sur la rafale de 8321.

### Traces au cycle d'une trame entière ancrées (nous 8321, Saturnus 8323) (2026-12-19)

Les deux traces d'une trame complète (478 660 contre 478 654 cycles : la trame dure le même temps) montrent que le
**nombre d'instructions diffère** : 200 789 chez nous, 192 212 chez Saturnus, soit 8 577 instructions de plus à durée égale.
Au point de départ commun (boucle `0x0600720e-0x06007228`, mêmes `r4`, `r5`, `r15`, `pr`), les registres de données
diffèrent déjà : `r0`=0 / `r3`=0xffffffdb / `r7`=0x240 chez nous, `r0`=0xa / `r3`=0xfffffffd / `r7`=0x1a chez Saturnus ;
le bit T (sr=101 contre 100) fait prendre un `bf` à Saturnus et pas à nous (`0x0600721a` : 0x0600721e contre 0x0600721c).
Conclusion de la mesure : la dérive de phase des rafales CD n'est pas un coût d'accès ni un écart de temps du cœur ; le jeu
exécute **un travail différent** (valeurs de boucle différentes) dès le début de la trame 8321. Cela relativise mon
verdict précédent (« écarts de la table d'objets sans effet ») : les différences de données persistantes de la table
d'objets WRAM (depuis f3894/f4878) sont à ré-examiner comme cause du travail différent à 8321.
Prochaine étape : remonter dans la trace de Saturnus (150 instructions avant le pc de départ) l'origine de `r7`/`r0`
(adresse lue) et comparer cette adresse dans les DSY WRAM des deux côtés à 8320.

**Rectificatif (même jour).** La conclusion « travail différent » ci-dessus est trop forte. Dans la trace de Saturnus, `r7`
est un compteur de boucle décroissant (0x1e puis 0x1d … 0x1a sur les 150 premières instructions) : les deux traces
commencent à des **itérations différentes** d'une même boucle parce que la coupure de trame tombe à un point différent. Les
registres de données différents au pc de départ n'indiquent donc pas, à eux seuls, un état de jeu différent ; seul le
nombre d'instructions (200 789 contre 192 212 pour la même durée) reste à expliquer, et il peut venir de la même
différence de phase. Pour conclure il faut comparer les traces **au même point logique** (début d'une itération de la
boucle principale du jeu), pas à la coupure de trame.

### Traces au cycle : la trace m0boy est exacte, le flot diffère à la commande CD (2026-12-19)

Vérification : relancer la trace m0boy avec `DEEPEEL_SAT_NOCHAIN=1` et les boucles d'attente accélérées désactivées donne un
fichier **identique à l'octet** (39 335 826 octets) : `step_branch_diag` journalise chaque instruction, le chaînage et
l'accélération des attentes ne retirent rien de la trace. Les « instructions manquantes » constatées plus haut sont donc de
vraies différences de chemin, pas un défaut d'émission.
Entre les deux écritures successives du registre de commande CD (pc `0x0606831e`, 11 occurrences de chaque côté) : 381
instructions / 946 cycles chez nous contre 408 / 959 chez Saturnus. À ce pc les registres de l'opérande diffèrent
(`r1`=0x2589001c, `r3`=0x25890020 chez nous ; `r1`=0x25890008, `r3`=0xfffe chez Saturnus) : les deux jeux traversent les
mêmes adresses de code pour des étapes différentes de la séquence de commandes CD (lecture de CR au lieu d'effacement de HIRQ),
et le premier accès coûte 11 cycles chez Saturnus contre 1 chez nous. À creuser : la séquence de lecture/écriture des
registres CD (HIRQ, CR1-4) et le coût d'un accès A-bus/CS2 (11 cycles mesurés côté Saturnus pour l'écriture HIRQ).

## Première différence mémoire persistante à 705 et DSY périmé (2026-12-19)

Observations de l'outil, NiGHTS, film `nye-nightsintrodreams-alllevels.bk2`.

- Le DSY `cap10k.dsy` utilisé jusqu'ici était périmé : un rejeu frais (`--replay-only`, 8 600 trames, `--dsy-window`) ne reproduit
  pas ses écarts à 515 (`+62d19`, `+cb041`). Ces écarts ne sont pas une divergence avec Saturnus.
- Sur le rejeu frais, le déterminisme est établi sur les trames 495-531 : couverture, fenêtre, sondes d'évènements, chaînage et attentes
  accélérées donnent le même état. Seule la zone ignorée `wram:1c00-2900` varie avec le journal d'évènements.
- Premières différences persistantes (`desync --persist 200 --until 8000`) : depuis 705 `+c8f94..95` et `+c9068..69`, puis 1721, 1978.
- Journal `memw` (nous : trame 704-705, Saturnus : 706, décalage de 2 trames) : même séquence d'écritures (zéro à 689/691, puis zéro, puis
  valeurs croissantes), même pas (+0x55), mais valeurs différentes : nous `0x2b3, 0x308, 0x740`, Saturnus `0xf686, 0xf6db, 0xfb0d`.
  Le pas suivant diffère de peu (`0x438` contre `0x432`). Les pc des écrivains diffèrent de 4 (`0600722a`/`0600722e`), convention de
  report des pc de la sonde Saturnus, pas du code différent.
- Piste : la valeur de base (écart `0xf3d3`) est une position ou un compteur accumulé ; identifier sa source (lecture au pc `060c4564`)
  demande le code du recouvrement chargé à 704, absent des états de vol (un seul état toutes les 1000 trames).

### Les valeurs divergentes de `+c8f94` viennent du FRC du SH-2 (2026-12-19)

Traces au cycle des trames 703-705 (nous) et 705-707 (Saturnus, étiquetage de trames décalé de 2 dans les traces ; les DSY, eux,
sont étiquetés à l'identique et leur WRAM ne diffère que de 2 octets à 704).

- Le code qui écrit `060c8f94` (recouvrement transitoire à `060c4500`-`060c4570`) lit le registre FRC du SH-2 (`fffffe12`/`fffffe13`) :
  nous lisons `0x02b3`, Saturnus `0xf686` (écart `0x0c2d` ticks). Le jeu s'en sert comme position ou graine aléatoire, d'où les valeurs
  différentes aux mêmes adresses ensuite (`+c9068`, puis 1721, 1978…).
- Le journal d'évènements de Saturnus ne rapporte pas les lectures des registres internes du SH-2 : le FRC n'est visible que dans la
  trace au cycle (champ `r=`).
- Lecture : le FRC dépend de l'instant absolu depuis sa remise à zéro. Les deux machines n'ont pas le même instant absolu à la même
  trame logique (écart d'horloge déjà mesuré, 15 675 ticks de base à 495, 23 293 à 8300). Si le jeu tire ses nombres aléatoires du FRC,
  tout l'écart de comportement (dont le boss) en découle.
- À vérifier : l'instant exact de la remise à zéro du FRC et le moment de lecture, côté nous et côté Saturnus, sur une lecture
  logiquement identique (première lecture après la même interruption V-blank).

Précision sur le FRC (calcul sur les lectures, à confirmer par une trace des écritures de FRC) : avec le diviseur /8 du modèle
(`frt_tick`, `saturn_devices.c`), `0x02b3` correspond à environ 5 400 cycles depuis la dernière remise à zéro côté nous, et `0xf686`
à environ 505 000 cycles côté Saturnus, soit plus d'une trame (478 660 cycles). Ce n'est donc pas une erreur de modèle du compteur :
le jeu lit le FRC à un moment logique différent de sa remise à zéro (une trame de plus chez Saturnus), c'est le même décalage de phase
logique que les autres écarts, vu à travers le FRC.

Essai négatif (2026-12-19) : préréglage du FRC maître à `0xf3d3` (variable d'essai, retirée ensuite) → la lecture à 704 donne exactement
`0xf686`, comme Saturnus, et l'instant de l'évènement ne change pas. Rejeu de 8 600 trames : écarts persistants avec Saturnus inchangés
(5 754 octets à 8000 contre 5 752 ; premiers écarts toujours à 705 `+c8f94`, `+c9068`). Le FRC n'est donc pas la cause des écarts : la
phase du FRC suit celle du jeu et ne la crée pas. Aucun patch conservé.

### Avant 8494 : ce qui diffère dans la WRAM (2026-12-19)

Rejeu frais (8 600 trames) contre Saturnus, étiquettes de trames identiques :
- à 703, 2 octets seulement diffèrent (`+ffeda`). À 705, 1 439 octets (le côté nous est un pas d'avance sur des indicateurs de
  `+66284..+66e3f`), à 706 il n'en reste que 11 : l'avance est transitoire.
- depuis 8000, un tampon de 3 Ko (`+dc043..+ddedb`) diffère en permanence (13 000 octets à 8470), ainsi que quelques octets isolés
  (`+66f6f`, `+66fc7`, `+70c93`, `+c8f94`, `+c9068`) ; ils ne croissent pas.
- les nouvelles zones apparaissent entre 8487 et 8490 : `+00ff6` (8488), `+2ff34` (8489), puis `+0c638..+0cdd9`, `+21a88`, `+289a5`,
  `+d1a06` (8490). `+00ff6` est la pile (écrite à `06000ff4`, valeurs identiques des deux côtés) ; le journal `memw` de Saturnus
  attribue ces écritures au CPU 0 avec des pc variés (`0600cb62`…), le nôtre au CPU 1 avec deux pc fixes (`0601fe98`, `0602000a`).
  Les valeurs écrites sont les mêmes ; l'attribution du CPU et du pc par la sonde Saturnus est à vérifier (pile de l'esclave ?).
- À faire : le premier écart de logique de jeu est dans `+0c638..+0c707` / `+0cd56..+0cdd9` à 8489-8490 ; journal `memw` de ces zones
  des deux côtés pour identifier l'écrivain.

### Mesure sans les tampons de travail : l'avance se creuse à partir de 8512 (2026-12-19)

Même rejeu frais contre Saturnus, `--ignore wram:1c00-2900 --ignore wram:dc000-ec000` (les tampons `dc000-ec000`, environ 8 Ko, diffèrent
en permanence depuis 8000 et masquent le reste). Octets différents à la même étiquette de trame :

| trame | 8485 | 8487 | 8489 | 8491 | 8493 | 8495 | 8500 | 8510 | 8512 | 8514 | 8520 | 8530 | 8550 | 8590 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| octets | 11 | 11 | 266 | 725 | 802 | 359 | 262 | 19 | 194 | 551 | 790 | 1 166 | 1 658 | 2 885 |

- Jusqu'à 8487 : 11 octets (indicateurs isolés). Entre 8488 et 8510 l'écart monte puis revient à 19 : une avance d'un pas de logique
  (jeu à 30 Hz, écriture toutes les 2 trames) qui se résorbe. À partir de 8512 elle ne se résorbe plus et croît jusqu'à 2 885 octets à 8590.
- Journal `memw` de `0600c638..` (trames 8486-8492) : nous écrivons à 8487, 8489, 8491, Saturnus à 8486, 8488, 8490 ; la suite de valeurs
  de `0600c684` est la même (`ea4`, `3be`, `0`, `3be`) mais décalée d'un pas : nous sommes en avance d'un pas de logique à cet endroit.
- Premières valeurs réellement différentes après la résorption : `+0c69a..+0c727` (A=a7, B=b3) à 8514, `+0cd62..+0cd93` (A=27, B=1e),
  `+0cda5` (A=46, B=26). Ce sont des valeurs de jeu (positions ?), pas des indicateurs : candidates pour la cause du boss.
- L'écart d'écran de 4,6 % à 8494 correspond à l'avance transitoire (8489-8500), pas à la divergence de contenu qui commence vers 8512.

### Journaux irq/dma 8508-8518 : le jeu de Saturnus est en avance d'une trame (2026-12-19)

Watch avec `DEEPEEL_EVLOG_KINDS=irq,dma` (côté nôtre) et `REF_EVLOG_KINDS=irq,dma` (Saturnus), trames 8508-8518.

- Les deux côtés exécutent la même séquence de transferts, mais Saturnus la lance une trame plus tôt dans l'étiquette de trame : DMA
  `060dc000 → 05c00000` et `060e2000 → 05c06000` (pc `06004dae`/`06004df8` chez nous, `06004db2`/`06004dfc` chez Saturnus, soit le
  même code décalé de 4 octets de convention) à la trame 8511 pour Saturnus et 8512 pour nous.
- Le transfert de liste VDP1 `060ca000 → 05f00000` (pc `0600d496`) est vu chez Saturnus aux trames 8514, 8515 et 8516 ; il n'apparaît
  pas dans la fenêtre 8511-8514 chez nous.
- Les écritures de la boucle `0600ca3a..` suivent le même décalage : nous à 8513/8514/8515, Saturnus à 8512/8515/8516. La rafale de 27
  écritures arrive à 8514 chez nous, 8515 chez Saturnus : le décalage de pas de logique se déplace donc d'une trame à l'autre autour
  de 8512-8515, il ne s'agit pas d'un décalage constant.
- Conséquence : la cause est à chercher dans ce qui décide de lancer le DMA `060dc000` (pc `06004dae`), c'est-à-dire l'état attendu par
  cette routine (fin de dessin VDP1 ou fin de DMA précédent), et non dans les écritures de la boucle ca3a.

Lecture du code du DMA `060dc000` : les états de vol aux trames 704 et 8000 (`DEEPEEL_FLIGHT_DISK_EVERY`) ne contiennent pas ce code
à `06004d60..06004e10` (données). Le code est un recouvrement transitoire, copié puis exécuté, comme l'écrivain FRC. Pour le lire il
faut un état pris pendant son exécution (trame 8511-8512) ou le tracer au cycle avec `DEEPEEL_SAT_CYCLETRACE` sur 8510:8513.

### Trace au cycle 8510-8513 : même code, même déclencheur, cadence de pas différente (2026-12-19)

Traces `ct` des deux côtés (`ct8510/our.ct`, `ref.ct`, 184 Mo chacune) :

- Le flux d'instructions menant au DMA `060dc000` est identique des deux côtés (pcs décalés de 4 chez Saturnus) : boucle d'attente
  de 3 instructions `06004bde..be2` (sondage d'un indicateur), puis `06000840..` → `06004ce8` → `060069b4` → `060681ce` → `0600d1f8` → `06004d34..d9c`.
  Le déclencheur est le même : la boucle sort après l'IRQ SCU 0x40 (début de VBlank), le DMA part 300 ticks plus tard. L'écart à
  8511/8512 n'est donc pas un chemin de code différent, mais une trame de pas de logique en plus d'un côté.
- IRQ 0x4d (fin de dessin VDP1) : Saturnus à 8512, 8514, 8516 (retard après VBlank-out : +147k, +26k, +26k ticks) ; nous à 8511, 8513,
  8515, 8517 (+148k, +144k, +26k, +51k). Les durées de dessin varient avec le contenu de la liste, qui dépend déjà de l'état décalé :
  c'est un effet, pas une cause.
- Cadence des écrivains `0600c69a..` : Saturnus 8508/8510/8512 puis 8515 (un pas de trois trames : le jeu a manqué un VBlank), nous
  8509/8511/8513 puis 8514 (pas de une trame). L'avance de deux trames vient donc de **pas de logique plus longs chez Saturnus à
  certains endroits** (lag du jeu : le travail d'une trame dépasse la période), pas de l'horloge ni d'un déclencheur d'IRQ.
- Piste restante : ce qui rallonge le pas chez Saturnus entre 8512 et 8515 (durée SH-2 de la boucle de construction de liste
  `0600ca04..`, effets de cache/bus, ou attente de fin de dessin VDP1 plus longue). À mesurer : cycles SH-2 par pas de logique des
  deux côtés sur 8480-8520, pour voir si Saturnus consomme systématiquement plus de cycles par pas.

### Cycles par pas de logique, trames 8509/8510 (nôtre/Saturnus) (2026-12-19)

Mesure sur les traces `ct8510` (étiquettes décalées de 1 : notre 8509 = Saturnus 8510). Hors boucle d'attente `06004bde..be2` :

| | instructions tracées | cycles consommés |
|---|---|---|
| nous | 80 446 | 145 994 |
| Saturnus | 86 791 | 147 024 |

- Le nombre d'instructions diffère car Saturnus journalise une ligne de plus par itération de boucle (5 pcs contre 4 pour `0601f096..9c`)
  mais les cycles par itération sont identiques (16 cycles par itération de `0601f09c`/`0600cff4` des deux côtés, répartition 4/12 et
  3/11 décalée d'une ligne). Ce n'est pas une différence de timing.
- L'écart réel est de 1 030 cycles (0,7 %) par pas, réparti : 2 000 itérations à 12,05 contre 12,09 cycles, 1 040 itérations à
  15,92 contre 16,07. Saturnus a des queues d'attente un peu plus longues (arrêts de 7, 15, 19, 20, 24, 27 cycles, absents chez nous).
- Le pas de logique est proche de la période de trame (un VBlank manqué suffit à ajouter une trame) : un écart de 0,7 % par pas
  explique que Saturnus bascule vers 3 trames là où nous restons à 2. Les queues d'attente de Saturnus (accès bus B ou VDP1/VDP2 retardés
  par la contention) sont la piste : comparer la distribution des arrêts de `0600d004`/`0600cff4` (zone de listes `060ca000`) avec la
  contention VDP1 modélisée dans m0boy.

Répartition de l'écart de 1 030 cycles par région de 256 octets (même pas 8509/8510) : une fois les boucles à cheval sur deux
régions regroupées (`0600cf00..d100` : 36 348 contre 36 427 ; `0601f600..f700` : 14 467 contre 14 371), il ne reste aucune zone
dominante. L'écart se répartit en dizaines de petits blocs exécutés une fois (gestionnaires d'IRQ, appels
`06007c00`, `06006000`, `06019400`, de 150 à 180 cycles chacun). Il n'y a donc pas de cause locale unique à corriger par cette voie :
la piste est un modèle de contention de bus générique (accès bus B et DMA concurrents) à comparer à Saturnus accès par accès.

### Rectificatif : étiquettes de trame de Saturnus décalées de +1 vers 8510 (2026-12-19)

Journal `regw` des deux côtés (`ev18`) : la même écriture SCU/VDP1 (DMA `060dc000`, `05d00002`/`05d00004` de début de dessin) tombe à
l'étiquette **8510 chez nous et 8511 chez Saturnus**, à 23 000 ticks près (la dérive d'horloge absolue connue). Les étiquettes de
Saturnus sont donc en avance de +1 par rapport aux nôtres autour de 8510 (comme les +2 observés dans les 700).

Conséquences, qui corrigent les deux sections précédentes du 2026-12-19 :
- « Le DMA `060dc000` part une trame plus tôt chez Saturnus » est **faux** : c'est le même événement, vu avec une étiquette décalée.
- Avec l'étiquette de Saturnus moins 1, les écrivains `0600c69a..` donnent : Saturnus 596 à 8507/8509/8511 puis 27 à 8514, 1580 à 8515 ;
  nous 596 à 8509/8511/8513 puis 27 à 8514, 1580 à 8515. Les deux côtés se rejoignent à 8514, mais **nous exécutons un pas
  de logique de 596 écritures de plus (à 8513)** : Saturnus fait un seul pas de trois trames (8511 → 8514) là où nous en faisons
  deux (8511, 8513). C'est l'« avance d'un pas » connue, et elle se produit exactement là.
- L'appariement des traces au cycle (notre 8509 = Saturnus 8510) était correct, donc la mesure de cycles par pas (0,7 %, dispersée)
  reste valable.
- Le watch ne décalait pas les images de la même façon : à confirmer en recalant l'étiquette de Saturnus avant toute lecture de journal.

Essai négatif : journal `memw` de `060fcc40:40` (zone pointée par r12/r13 pendant la boucle d'attente `06004bde`), trames 8508-8516 : aucune
écriture des deux côtés. L'indicateur sondé par la boucle n'est pas dans cette zone ; son adresse n'est pas lisible dans les états
de vol (code de recouvrement). Prochaine étape : trace au cycle avec adresses de lecture (ou journal `memr`, à déclarer dans
`evlog_saturn.h`) sur la boucle `06004bde..be2` pour obtenir l'adresse et la valeur du drapeau qui libère le pas de 8513 chez nous
et pas chez Saturnus. Le watch de comparaison VDP1 n'a rien révélé : les écritures `05d0xxxx` (TVMR/FBCR/PTMR) ont la même cadence des deux côtés.

### Le pas supplémentaire de 8513 : décision prise sur un compteur r7 (2026-12-19)

Traces au cycle `ct8513` (nôtre 8512:8514, Saturnus 8513:8515, étiquette de Saturnus = la nôtre + 1) :

- Au premier branchement de la trame 8513 (nôtre), le vecteur d'IRQ SCU mène à `06004e60` (gestionnaire « lourd », 10 195 branchements
  dont la boucle écrivain `0600ca3a`) alors que Saturnus, à la trame équivalente (8514), mène à `06004afa` (gestionnaire léger, 1 091
  branchements). Saturnus ne ré-exécute ce gestionnaire lourd qu'une trame plus tard (8515 = notre 8514).
- Dans le gestionnaire lourd de la trame précédente (nôtre 8512, Saturnus 8513), la décision se prend à `0602ec24..ec28` (nôtre) /
  `0602ec26..ec2e` (Saturnus) : une routine décrémente `r7` (`dt r7`) et, selon le test, revient au gestionnaire lourd (`6004bae`,
  nous) ou continue vers `0600e4f8` (Saturnus). Nous arrivons avec **r7 = 2 et Saturnus avec r7 = 1** : la décrémentation fait 1 chez
  nous (T=0, le pas relance) et 0 chez Saturnus (T=1, le pas se termine).
- r7 est un registre callee-saved du contexte principal, restauré depuis la pile à `06004e54` : il vaut déjà 5 chez nous contre 4
  chez Saturnus dans la boucle d'attente de la trame 8509/8510. L'écart de 1 est donc porté par l'état du jeu depuis au moins
  quatre trames : c'est un compteur de trames / de pas dont la valeur initiale ou la dernière réinitialisation diffère d'une unité.
- Hypothèse la plus probable : r7 est chargé avec le nombre de VBlanks écoulés pendant le pas précédent (mesure de la durée du pas) ;
  un pas qui dépasse la période d'une trame chez Saturnus (0,7 % de cycles en plus) donne une valeur plus grande et décale la suite d'une
  trame. À vérifier en suivant r7 (valeur chargée, adresse source) sur la trace de la trame 8506-8509 des deux côtés.

### Rectificatif 2 : appariement par étiquette égale, les sections « r7 » et « cycles par pas » ci-dessus sont à ne pas utiliser (2026-12-19)

J'avais capturé Saturnus sur `N+1` pour nous sur `N` en supposant un décalage d'étiquette de +1. Les traces `ct8503` montrent que
`r7` (compteur décrémenté une fois par trame) a les mêmes valeurs **à étiquette égale** (8504-8507 : `a,9,8,7,6` des deux côtés ; 8512 :
`2,1` ; 8513 : `1`), donc le décalage de +1 n'existe pas dans les traces au cycle ; la valeur 5 contre 4 et la différence r7=2 contre
r7=1 étaient des artefacts de mon décalage de capture. Les sections « Cycles par pas de logique, trames 8509/8510 »
(0,7 %, mesure à refaire à étiquette égale) et « Le pas supplémentaire de 8513 : décision prise sur un compteur r7 » sont donc invalides.

Résultat valide, à étiquette égale (trames 8512-8514, `ct8513`) :
- Gestionnaires identiques : lourd `06004e60` aux trames 8512 et 8513 des deux côtés, léger `06004afa` à 8514 des deux côtés.
- La boucle écrivain `0600ca3a` (48 itérations) s'exécute à **8512 chez Saturnus** et à **8513 chez nous** (puis 9 itérations à 8514
  chez nous) : le même travail arrive environ une trame plus tard chez nous, à l'intérieur d'un gestionnaire qui démarre au même moment.
- Au début de la trame 8512 nous sommes à une autre étape de l'écriture de registres VDP1 (r2 = `25d00002` chez nous, `25d00004` chez
  Saturnus) : les bornes de trame ne tombent pas au même point du gestionnaire, ce qui est cohérent avec la dérive d'horloge absolue.
- Les écritures `memw`/`regw` du journal d'évènements (qui portent un tick absolu) restent la seule méthode fiable d'appariement.
  À faire : apparier les événements par `t` absolu moins la dérive, pas par numéro de trame.

### Première divergence de chemin à étiquette égale : lecture de registre VDP1 dans le gestionnaire lourd (2026-12-19)

Trame 8513, gestionnaire lourd `06004e60` (même entrée des deux côtés, mêmes r0-r7 jusqu'à `06004e8a`) : la première
différence de flot est vers `06004e94..06004e9c`. Après une première lecture de `25d00002` (r0 = 1 des deux côtés), nous
obtenons r0 = 0 à `06004e96` et poursuivons (lecture de `25d00004`, puis le pas de logique lourd `601f068`) ; Saturnus garde
r0 = 1 et saute en `06004ed8..06004f24`, puis revient au répartiteur sans lancer le pas lourd. Le pas lourd (48 itérations de
`0600ca3a`) s'exécute donc à 8512 chez Saturnus et à 8513 chez nous.
La cause est une valeur lue dans un registre VDP1 (`25d00002` FBCR / `25d00004` PTMR) ou le test qui l'exploite : la lecture
n'est pas journalisée côté Saturnus (pas de `regr` VDP1), il faut l'ajouter au journal (à faire côté `satref` et m0boy) pour
comparer la valeur et le tick exact. Non résolu : aucun correctif.

### Rectificatif 3 : l'étiquette de trame de Saturnus vaut bien +1 depuis le démarrage, le rectificatif 2 est faux (2026-12-19)

Journal des écritures VDP1 PTMR (`05d00004`) sur toute la plage 0–8510 (`ev21`, 4131 écritures des deux côtés) : le décalage
d'étiquette (Saturnus − nous) vaut **+1 de la trame 923 à la trame 8510 sans aucun saut** (des sauts transitoires avant 923 :
−129, +2, −11, −230). Les étiquettes d'évènements ET de traces au cycle de Saturnus sont donc égales aux nôtres +1 en
permanence : la cadence A/B (FBCR seul / FBCR+PTMR) est identique avec ce décalage, et le « pas lourd supplémentaire » à
l'étiquette 8513 chez nous (contre le gestionnaire léger chez Saturnus) est une vraie différence.
Conséquence : l'appariement « à étiquette égale » du rectificatif 2 comparait deux instants distincts ; la comparaison valide de
`r7` est celle d'avant (nous N contre Saturnus N+1) : **r7 vaut une unité de plus chez nous** (nous 8504 : `a,9` contre Saturnus
8505 : `9,8`). C'est le compte à rebours qui décide la durée de l'épisode du gestionnaire lourd ; il faut en trouver la
recharge (trames 8497-8503), pas le décalage d'horloge.

### Mesure croisée : étiquettes de traces au cycle et d'évènements (2026-12-19)

- Traces au cycle (`ct8497`, nous 8497-8503, Saturnus 8498-8504) : le compte à rebours `r7` vaut les mêmes valeurs aux mêmes
  étiquettes de trace (nous 8498 : `10,f` ; Saturnus 8498 : `10,f`), et décroît d'une unité par demi-trame des deux côtés.
- Évènements VDP1 PTMR (`ev21`, 0-8510) : l'étiquette d'évènement de Saturnus vaut la nôtre +1 de la trame 923 à 8510, sans saut.
- Les deux faits ne se concilient que si les étiquettes de trace de Saturnus et d'évènement de Saturnus diffèrent d'une unité :
  les étiquettes de trace au cycle de Saturnus ne sont pas celles de son journal d'évènements. **Il faut donc apparier traces et
  évènements par le tick absolu, pas par numéro de trame** ; les rectificatifs 1 à 3 ci-dessus sont chacun valables dans une
  convention différente. Le diff WRAM stable à `+1db0..+1fdf` (pile d'interruption, à ignorer) n'est pas la cause.
- Statut : cause de l'épisode lourd supplémentaire non identifiée ; prochaine étape = `regr` sur la variable lue à `06004e94`
  (adresse à obtenir de la trace : valeur de r0 chargée avant `06004e96`) avec appariement par tick absolu.

### Première différence d'évènement, appariée par la séquence de `060ffc00` (2026-12-19)

Journal `memw` de `060ffc00:16` (`ev22`, nous 8495-8516, Saturnus 8495-8516, étiquettes Saturnus = nôtres +1) : les deux séquences
(adresse, valeur) sont identiques pendant 117 écritures, de nous 8495 / Saturnus 8496 jusqu'à nous 8512 / Saturnus 8513 inclus. Puis :
- Saturnus, tick 4 060 531 675 : le code `0600ecae` écrit `060ffc00 = 1` (chemin pris quand le décompte `dt r7` arrive à zéro) ;
- nous, tick 4 060 643 368 : `06004f64` écrit `060ffc0c = 00001c9b` (début du pas lourd de 596 écritures), le chemin de Saturnus n'est pas pris.
C'est la confirmation, par un journal d'évènements apparié sur une séquence de valeurs (donc sans ambiguïté d'étiquette),
que nous bouclons une fois de plus que Saturnus dans le décompte `r7` (voir plus haut : r7 vaut une unité de plus chez nous aux
mêmes instants réels, de nous 8497 / Saturnus 8498 au moins). Reste à trouver où ce décompte est chargé.

### Premier écart de flot dû à une donnée : fonction `06007bd8..06007c28` (2026-12-19)

Traces au cycle `ct8490` (nous 8490-8496, Saturnus 8491-8497), alignées sur le premier `0603058c` (nous) / `06030590` (Saturnus) de
la trame, les branches pris sont identiques pendant 21 sauts, puis divergent à `06007c20` (nous, vers `06007c26`) contre
`06007c60` (Saturnus, vers `06007cc0`) : un test sur des valeurs de registres différentes, pas un défaut d'horloge.
À ce point, r1 et r12-r15 sont égaux ; r2 `800000` contre `4000`, r3 `0` contre `8000`, r5 `0` contre `ff818200`, r6 `d2a000`
contre `ddf000`, r7 `800000` contre `ffec7200` (valeurs de type virgule fixe : coordonnées/vecteur). La fonction est donc déjà
alimentée par des données différentes à nous 8491 / Saturnus 8492, soit deux trames avant le gestionnaire lourd de 8513.
Prochaine étape : journaliser (`memw`) l'écriture des variables lues par cette fonction (adresses à tirer du bloc `06007bd8`).
Le décompte `r7` du gestionnaire n'est donc probablement qu'une conséquence d'une donnée de jeu différente plus en amont.

### Diff WRAM avant le boss (hors `1c00-2900` pile et `dc000-ec000` tampons), DSY aux mêmes étiquettes (2026-12-19)

- 8300 : 33 octets ; 8450 : 30 ; 8485 : 11 ; 8488 : 1384 (tampons `ca240..cabfc`, `ec801..`) ; 8491 : 725 dont des données de jeu
  (`0c638..0c727`, `0cd56..0cdd9`, `21a88`, `289a5`, `d1a06..d1a8d`, `f0c02`, `ffca0..ffcd1`).
- Écarts persistants et stables depuis 1500 au moins, à classer (probables artefacts d'initialisation, sans effet connu) :
  `+c8f94/+c9068` (A=15 B=fb), `+66f6f/+66fc7` (indicateurs d'objets 0/1 contre 0/4), `+70c93`.
- L'octet `+00ff6` alterne `41`/`55` avec une phase opposée entre les deux côtés (nous 8488 = `55`, 8491 = `41` ; Saturnus l'inverse) :
  c'est le seul indicateur de parité de trame trouvé dans ce diff ; sa cause (variable à `06000ff6`) reste à tracer par `memw`.

### Octet `06000ff6` : pile, piste fermée (2026-12-19)

Journal `memw` de `06000ff6:2` (`ev23`, 8440-8495) : toutes les écritures sont des empilements 4 octets à `06000ff4`, par de
nombreux pc différents des deux côtés (nous 8441 : `0601fe98`/`0602000a` ; Saturnus 8440 : une trentaine de pc). C'est un cadre de
pile, pas un indicateur de parité : la différence observée vient de l'instant du cliché dans la pile, pas d'une variable de jeu.
À ajouter à la liste des zones à ignorer dans le diff WRAM : `0ff4..0fff` (pile d'interruption).

### Première écriture de donnée de jeu divergente : 8489 / 8490 (2026-12-19)

Rectificatif sur l'appariement : l'étiquette de Saturnus vaut celle de m0boy plus 1 (rectificatif 3). Mes comparaisons précédentes
de `memw` et de traces au cycle sur `0600c638..c727` et sur `06021a56` mettaient en face les trames de même étiquette, donc deux
trames différentes ; leurs « écarts » (compteur `06021a56` à 67 contre 65, valeur `54fb` contre `7737`) sont des artefacts
d'appariement. Le compteur de trame `06021a56` est identique des deux côtés (même valeur à étiquette +1, écritures `42,43,44…`).

Appariement correct (nous *f* contre Saturnus *f*+1, journal `memw` de `0600c638:240`, 882 écritures par trame paire) :
- identiques pour 8479/8480, 8481/8482, 8483/8484, 8485/8486, 8487/8488 ;
- **première différence : 8489/8490**, 15ᵉ écriture, `0600c64c` : nous `0000da58` (pc `0600cac0`) contre Saturnus `0000e0a4`
  (pc `0600cac4`).

Remontée dans les traces au cycle (nous 8489, Saturnus 8490) : la valeur vient de `r3 = 8000/4000` calculés dans `06007bd8..06007c28`,
eux-mêmes alimentés par `r6` issu de `060303f6..06030660` (nous `4a83000`, Saturnus `00d2a000`, déjà relevés à 8491/8492). Le `r0` de
`0603048a` vaut `04db0000` chez nous, `01000000` chez Saturnus. À l'entrée de cette fonction les registres sauvegardés diffèrent
(`r11/r13/r14` : `15/15/1d` contre `0/4/3`) : ils viennent de deux boucles préalables différentes (nous `0602c272..c28e`, appelant
`060c42fc` ; Saturnus `0601eebe`/`0600d4f0`, appelant `0601eeb6`). Au-delà de ce préfixe, les chemins de code des deux traces coïncident
(comparaison de séquences de pages : 127 écarts mineurs sur ~14 000 pages).

Lecture : à la frontière de trame, les deux processeurs ne sont plus dans le même code (préfixe de ~5 000 instructions différent) :
c'est le décalage d'horloge cumulé déjà mesuré (15 675 ticks à 480, 23 293 à 8300) qui change la phase de la trame, et donc l'état
de la boucle préalable quand le calcul des coordonnées démarre. Le correctif reste à trouver côté horloge, pas côté donnée.

### Décalage d'horloge : constant, l'hypothèse de dérive est réfutée (2026-12-19)

Journal `irq` des deux côtés (0-8495), ticks du premier IRQ de vecteur `40` de chaque trame (nous *f*, Saturnus *f*+1) :
décalage −15 677 ticks à 100, −23 300 dès 1100 (saut unique de −7 615 entre 300 et 1100), puis **constant à ±10 ticks de 1100 à
8300** (−23 288..−23 299), −23 273 à 8300 et −23 319..−23 275 entre 8480 et 8490. Il n'y a donc aucune dérive d'horloge entre 1100 et
le boss : la lecture « le décalage cumulé change la phase de la trame » de la section précédente est fausse. Le décalage absolu est
constant (différence de démarrage), seule la gigue de quelques dizaines de ticks existe, et elle s'accroît à 8300 (±20) puis 8480 (−46).
Reste à expliquer pourquoi le préfixe de code à la frontière de trame diffère à 8489 (état de jeu, pas horloge) ; le saut de
−7 615 ticks entre 300 et 1100 est à localiser aussi.

### Bloc `060ffc20..060ffc4f` : pas de divergence de valeur avant 8489 (2026-12-19)

Journal `memw` de `060ffc20:48` (8470-8492), séquences de valeurs par adresse, nous *f* contre Saturnus *f*+1 : les valeurs et leur
ordre par adresse sont identiques ; les seules différences sont des écritures qui passent d'une trame à la suivante (`060ffc2f` :
8481/8482 et 8488/8489 ; quelques doublons de `060ffc28/2e/36/37` en plus ou en moins), c'est-à-dire que la frontière de trame tombe
à un autre endroit du même travail. Aucune donnée de ce bloc ne diverge avant la valeur `da58`/`e0a4` de `0600c64c` à 8489/8490.
Piste suivante : journaliser les entrées du calcul de `06030400..06030490` (objets lus via `060fe4b0`) sur 8486-8490.

### Bloc `060fe400..060fe48f` : tampon de travail, non comparable adresse par adresse (2026-12-19)

Journal `memw` de `060fe400:400` (8440-8489, étiquette normalisée) : les séquences par adresse diffèrent dès 8441 (215 écritures contre
205 sur `060fe400`, valeurs d'objets différentes dès l'indice 5-7). C'est un tampon de copie locale d'objets : l'ordre dans lequel
les objets y passent diffère entre les deux côtés, donc la comparaison par adresse ne désigne pas la première donnée fausse.
Piste fermée ; à comparer par objet (clé = pointeur d'objet écrit en `060fe400`) plutôt que par adresse.

### Objet `060d1a50` : identique de 8300 à 8488, premier écart d'écriture à 8489 (2026-12-19)

Journal `memw` de `060d1a50:100` (8300-8492, nous *f* contre Saturnus *f*+1) : les 192 écritures de chaque champ sont identiques
partout, sauf à 8489 : `060d1a68` (nous 0 / Saturnus `0000b9bf`), `060d1a80` (`10000000` / `11f9f800`), `060d1a88` (`10000000` /
`124e3800`), toutes écrites par la fonction `06018e9c..06018ea8` (pc nos `06018ea2`, Saturnus `06018ea6`). Cette fonction reçoit ses
arguments de `06019318..06019350`, où nos registres `r3/r4/r13` valent 0 alors que ceux de Saturnus valent `372`/`060d1a6f`/`ffffb9bf`
(`r14` : `fffffe00` / `4e`). Le chemin `060191a2` (nous) / `060191a6` (Saturnus) charge `r3` après `r3=0602b2f8` : nous lisons `0`,
Saturnus `10000000`. La table `0602b2e0..0602b33f` (écrite à 373) est identique et immuable des deux côtés, donc la valeur lue vient
d'ailleurs (champ d'objet ou autre). Le premier écart est donc une lecture de donnée, pas une écriture de table.
Suite : identifier l'instruction de `060191a2` (désassemblage) et la source de la valeur lue ; puis, si la source est un registre
matériel ou un état de périphérique, comparer au code de Saturnus.

## Répartition des listes VDP1 : première divergence à 1377, pas au boss (2026-12-19)

Journal `dma` complet (trames 300 à 8490, pairage avec décalage d'étiquette +1) :

- Les DMA `060ca000`/`060ffce0`/`06034bxx` sont identiques de bout en bout.
- Les deux listes de commandes VDP1 (`060dc000` → `05c00000`, `060e2000` → `05c06000`) ont toujours la même somme d'octets
  des deux côtés, mais **la répartition diffère** pour la première fois à la trame 1377 (nous 5090/3586, Saturnus
  5058/3618, soit une commande de 32 octets), puis sur 2071 trames jusqu'à 8478.
- Le temps de DMA est le même par octet (571 ticks pour 1090 octets chez nous, 674 pour 1282 chez Saturnus, ≈0,525 tick/octet) :
  les cycles du DMA et de la boucle d'attente `25fe007c` ne sont pas en cause.
- La longueur de la liste 1 est `[060ffc60] - [060fff2c] + 2` (code `06004db4..06004dd4`) : le constructeur de commandes
  du thread principal est coupé à l'instant où le V-Blank déclenche le DMA. Aucune écriture sur `060fff2c` en 1373-1377, donc
  l'écart est la **phase du thread principal par rapport à l'interruption**, d'une commande, pas une variable de jeu.

Piste suivante : mesurer, à la trame 1377, le nombre d'instructions exécutées par le thread principal entre le début de trame
et le V-Blank des deux côtés (trace de cycle courte) pour situer où la phase glisse.

## Cause du boss : coût VDP1 des lignes partiellement hors clip (2026-12-19)

Trace de cycle de la trame 1376 (nous) contre 1377 (Saturnus) : le V-Blank arrive au même tick (écart 1), mais l'interruption
de fin de dessin VDP1 (`0x4d`) arrive 408 ticks plus tôt chez Saturnus (73 391 contre 73 799 ticks après le début de trame).
Le coût de dessin d'une même liste diffère donc, ce qui décale la phase du thread principal (répartition des listes
`060dc000`/`060e2000`, voir la section précédente).

Comparaison commande par commande (`DEEPEEL_SAT_VDPDBG=2` contre `REF_V1CMD`) : 4 commandes sur 274 ont un coût différent
(sprites et polygones coupés par le bord de l'écran, 48 contre 36, 555 contre 315, 175 contre 130). Cause : notre
estimation comptait tous les pixels parcourus d'une ligne, alors que Saturnus (`DrawLine`, `drawn_ac`) arrête la ligne au premier pixel
hors clip après qu'elle a dessiné, pré-clippe avec le rectangle utilisateur quand seul celui-ci est actif, et parcourt
depuis l'autre extrémité une ligne horizontale qui commence hors clip (`swapped`).

Correctif m0boy `9b83fad` (fidélité matérielle, pas de patch de compatibilité) : `v1_quad` suit exactement ces trois règles. Coût
de la trame 1376 : 67 379 des deux côtés (67 685 avant).

Watch de 10 600 trames : aucun écart d'écran ≥ 90 % de 8 494 à 9 793 (combat entier, `diff_pct` 0,000 sur 9 538–9 793).
Premier écart : 9 794, 99,5 % : Saturnus passe en fondu blanc (fin du boss), pas nous. À analyser.

## Boss : l'état caché diffère dès le premier coup, la fin du combat n'a pas lieu (2026-12-20)

Observations de l'outil, sur le film intégral (Saturnus = trame d'index +1).

**Chaîne de fin de niveau côté Saturnus** (adresses HWRAM) :
- trame 8784 : la tâche du boss (`060c0334`, objet `060d1440`) appelle la routine de défaite `060c0f84`.
  Elle crée l'objet de chronologie `060d2640` (tâche `0601bc58`, compteur 0x5a) et fait passer le boss à `060c0934`.
- trame 8991 : le compteur de la chronologie atteint 0x78, le gestionnaire `0601bee0` positionne le bit 0 de `060ffe55`.
- trame 8992 : l'objet `060d4da0` change de tâche (`0601c350`), la rampe de fondu s'écrit en VDP2 `25f80074` à partir de 9786 ; fondu blanc vers 9794.
- Chez nous la création de l'objet de chronologie n'a jamais lieu : l'écart de 9794 (99,7 %) est la conséquence, pas la cause.

**Compteur de coups du boss** : l'octet `060d145e` (écrit par `060c0438`).
- Mis à zéro à 8489 des deux côtés.
- Notre première écriture : 4 à la trame 8605, puis 3 (8650), 2 (8706), 1 (8766). Il n'atteint jamais 0.
- Saturnus : 2 à 8607, 1 à 8690, 0 à 8752. Il atteint 0, puis la boucle `060c0e16` met les 21 segments (`060d1458` : 0x14 → 0) à zéro à 8784.
- Les valeurs écrites à `060d1450`, `060d1454`, `060d145c..f` à l'initialisation (8514/8515) sont identiques ; l'écart apparaît à la première écriture du compteur, avant tout coup visible.
- Les coups arrivent donc à des instants différents (8605/8650/8706/8766 contre 8607/8690/8752) et la valeur écrite n'est pas la même : le boss lit une grandeur (position ou distance du joueur) qui diffère.

**Diff complet de la RAM à 8489** (`desync A B --domain wram --offset-b 8489 --ranges`) : 15 378 octets diffèrent, dont `0600c638..707`, `0600cd56..dd9`, `06001db0..1fef`, objets `060d1a06..1a8d` et la liste VDP1 `060dc063..`.
Ce diff est pris à la première trame comparée : il situe les zones à instruire, il ne désigne pas encore la première cause.

**Méthode** : un run par champ coûte 10 minutes, ce qui est trop. À faire : un seul run avec DSY4 de notre côté sur toute la plage 8300–8620 (pas seulement 16 trames), puis `desync` donne la première trame et la première plage qui divergent.

## Capture complète au premier écart (trame 981, fin du fondu du titre) (2026-12-20)

Commande : `desync run --watch … --frames 1030 --diverge-pct 5 --capture "*@960-1030"`, puis
`desync flight/diverge-f981/state.dsy watch_saturn.satref.dsy --offset-b N --ranges`.
Observation de l'outil : le dump est pris à l'écart de 50,5 % (trame 981), tous domaines.

- Le décalage d'appariement qui annule le décalage du fondu COA est `--offset-b 968` (notre trame d'index 969 de la capture).
  À ce décalage 516 octets de WRAM diffèrent ; le minimum de WRAM (185 octets) est à 970, où COAR diffère de 8 (un pas de fondu).
- Les octets de WRAM qui diffèrent sont groupés : `06001de0..1ff7` (tableau de tâches/ordonnanceur), quelques octets isolés `060baa37`, `060baa63`, `060bec53`, `060c8f94`, `060c9068`, `060d004b`.
  Ce sont des différences de phase, pas de contenu : le fondu et la scène sont à un pas près.
- VDP1 : 444 octets de la table de commandes (`vdp1+0x61…`, couleurs/ordre) ; son : 32 octets.

Conséquence : l'écart de 981 est un décalage de phase de l'ordre d'une à deux trames autour du fondu, et il se résorbe seul ensuite.
Pour le boss, la même capture (`--capture "*@8480-8620"` avec `--diverge-pct` à 2) doit être prise au premier écart soutenu (≈ 8495, 2,9 %), pas au 8500 forcé.

## Captures complètes avant le boss (trames 8330–8495) (2026-12-20)

Commande : `desync run --watch … --capture "*@8300-8460"` avec `DEEPEEL_DUMP_AT=8330,8360,8390,8420,8450` et `DEEPEEL_DIVERGE_RELATCH=1` (sans le relatch, seul le premier dump forcé est écrit).
Observations de l'outil :

- **Appariement** : la capture de notre côté a 16 trames ; pour comparer la trame A à la trame Saturnus A+1, `--offset-b` = première trame de notre capture − 1 (8440 pour le dump 8450). Un mauvais décalage donne des dizaines de milliers d'octets d'écart qui n'ont aucun sens.
- **Zone bruyante** : `06001db0..06001fff` et `06002000..` (pile et tampons de l'ordonnanceur) diffèrent à toutes les trames, y compris à 8330 : à ignorer avec `--ignore wram:0x1d00-0x2000` pour lire le reste.
- **Écart constant, déjà présent à 8330** (même valeur d'une trame à l'autre) : `0600c8f94/c9068` (0x15 contre 0xfb), `06066f6f` (0 contre 1), `06066fc7`, `06070c93`, `0602ff34`, `060289a5`. Ces octets diffèrent donc bien avant le boss ; ce sont les premiers candidats pour la cause (état de jeu lu plus tard par le boss).
- À 8450 il reste environ 12 600 octets de WRAM qui diffèrent après appariement ; la liste VDP1 `060dc2xx..` et les tampons `0602xxxx` en font l'essentiel (valeurs de phase).

Prochaine étape : remonter ces octets constants (`06066f6f` en premier) à leur première écriture avec `DEEPEEL_EVLOG_KINDS=memw` sur ces adresses, sur 7000–8330 des deux côtés.

## Première divergence des octets « constants » : trame 1717, boucle d'attente `0606c05c` (2026-12-20)

Journal `memw` sur `06066f6f..06066fcf`, trames 980–6000 (aucune écriture entre 6000 et 8335 des deux côtés ; l'écart y est donc figé, il naît avant).
Observation de l'outil :

- Les deux séquences d'écritures sont identiques pendant 769 événements, puis diffèrent à la trame Saturnus 1718 (la nôtre 1717) sur `06066fc4` : Saturnus écrit 2 là où nous écrivons 1.
- `06066fc4` est écrit en boucle (plusieurs centaines de fois par trame, même valeur) par `0606c05c` (nous) / `0606c060` (Saturnus, pc décalé de 4 comme partout) : c'est une boucle d'attente qui réécrit un drapeau jusqu'à ce qu'un évènement le fasse passer de 1 à 2.
- Nous écrivons 338 fois contre 335 pour Saturnus avant le même passage : l'évènement arrive 3 itérations de boucle plus tôt chez Saturnus, soit un écart de phase de quelques dizaines de cycles à l'intérieur de la trame 1717.
- Cet écart de phase est donc antérieur au boss de 6 800 trames ; il se propage dans les octets `06066f6f`, `06066fc7`, `06070c93` comme des compteurs de boucles d'attente.

À faire : identifier l'évènement qui fait passer `06066fc4` de 1 à 2 (interruption, fin de DMA, VDP1) avec `DEEPEEL_EVLOG_KINDS=irq,dma,vdp1` sur 1716–1718, et comparer son tick exact des deux côtés.

## Évènements irq/dma autour de 1715 : durée de dessin VDP1 plus courte chez nous (2026-12-20)

`DEEPEEL_EVLOG_KINDS=irq,dma` sur 1714–1719 des deux côtés (vecteurs SCU : 0x40 VBlank-in, 0x41 VBlank-out, 0x4d fin de dessin VDP1, 0x4b fin de DMA 0 ; l'horloge de Saturnus est décalée de ≈ 22 900 ticks, constante).
Observation de l'outil :

- Les périodes de trame sont les mêmes (0x40 → 0x40 : 478 612 / 478 628 chez nous, 478 293 – 478 671 chez Saturnus).
- Le délai VBlank-out (0x41) → fin de dessin VDP1 (0x4d) de la trame qui précède le décalage de phase : **149 303 ticks chez nous, 152 667 chez Saturnus** (écart −3 364, soit 2,2 %).
- Le dessin finit donc plus tôt chez nous, l'attente `0606c05c` voit l'évènement plus tôt ou plus tard selon le cas, et le drapeau `06066fc4` passe de 1 à 2 à une itération différente.
- Cette trame (≈1715 chez nous) n'est pas celle de la correction DrawLine : le modèle de coût VDP1 reste faux sur un autre type de commande.

À faire : journal par commande VDP1 (type, taille, pixels, coût) des deux côtés sur cette trame, et comparer la somme à 149 303 / 152 667.

## Coût VDP1 par commande, trames 1701–1717 : identique ; l'écart de 3 364 ticks est ailleurs (2026-12-20)

`DEEPEEL_SAT_VDPDBG=2` (nous) contre `REF_V1CMD` (Saturnus, stderr conservé dans `ref.err`), trame Saturnus = la nôtre + 1.
Observation de l'outil :

- La somme des coûts de chaque liste est **identique des deux côtés** sur toutes les trames comparées (43 889, 43 555, 42 946, 42 598, 42 837, 42 161, 42 465, 42 843, 42 492). Quelques commandes ont un coût différent à 1709, 1711, 1713 (par exemple 71 contre 555 pour le même contrôle `1002`/`1012`), mais c'est un décalage d'ordre dans la liste : les sommes concordent.
- Le modèle de coût des commandes n'est donc plus en cause sur cette fenêtre.
- Le délai VBlank-out (0x41) → fin de dessin (0x4d) n'est pas proportionnel au coût de la liste, ni chez nous (149 303 / 149 262 / 149 479 pour des listes de 42 843 / 42 492 / …) ni chez Saturnus (152 667 et 150 431 pour 42 843 et 42 492). Chez nous il est presque constant, chez Saturnus il varie de 2 236 ticks pour 351 de coût.
- Il y a donc un terme variable chez Saturnus que nous n'avons pas : latence de démarrage du dessin après le VBlank-out, effacement du tampon (VDP1 erase/swap), ou attentes de lecture VRAM/cache de texture.

À faire : lire dans `vdp1.cpp` de Saturnus ce qui est ajouté au compteur entre le VBlank-out et la première commande (effacement, `CycleCounter` initial), et le comparer à `v1_start` de m0boy.

## VDP1 : le walk reçoit exactement l'attente planifiée (m0boy 1b95795), le boss ne bouge pas (2026-12-20)

Journal de chaque mise à jour VDP1 (`DEEPEEL_SAT_V1UPD=1` contre `REF_V1UPD`, Saturnus recompilé avec la trace) : le gestionnaire d'évènement de Saturnus reçoit
exactement l'attente prévue (`cyc` = 263 ou `-crédit`), jamais le dépassement du CPU. Chez nous, `vdp1_event` passait au walk les ticks cumulés (272, 320…) :
un crédit tombant à 1..8 au lieu de 0 faisait lire une commande plus tôt (`cc=-311` chez nous, `0` chez Saturnus à la deuxième mise à jour).
Corrigé : le walk reçoit l'attente exacte, le reste est reporté. Les séquences `(cyc, crédit)` sont maintenant identiques à Saturnus sur 1713 et 1715
(105 mises à jour des deux côtés).

Observation de l'outil : la durée totale d'une liste est égale (45 313 contre 45 418 cycles, le surplus venant du premier appel), donc le coût VDP1 n'est pas la cause
du retard de 3 364 ticks entre 0x41 et 0x4d : ce délai est celui de la prise de l'interruption par le CPU (0x41 et 0x4d sont prises l'une après l'autre au même `pc` chez Saturnus,
fin d'une section masquée), donc le travail du CPU entre deux interruptions, pas le VDP1.

Watch de 10 600 trames avec ce correctif (arrêté à ≈ 8 570) : même profil qu'avant, `diff` ≥ 5 % à 990 (58 %), puis dès 8 530 (5,6 %), 26 % à 8 562 : le boss reste désynchronisé.
Les 1717 `06066fc4` : drapeau écrit à 2 chez nous à `t = 807 799 862`, chez Saturnus à `807 777 138` (écart −22 724, l'horloge de Saturnus étant en avance d'environ 22 900) : le
passage est maintenant aligné à ≈ 180 ticks près.

À faire : la cause est dans le travail du CPU principal (masque d'interruption), pas dans le VDP1 : comparer la durée de la section masquée précédant la prise de 0x41/0x4d.

## Première divergence de contenu du bus externe : répartition des listes VDP1 dès 1707 (2026-12-20)

Journaux `regw` (SCU `0x25fe0008`, comptes des deux DMA de listes) et `memw` des pointeurs de listes `060ffc5c`/`060ffc60`, trames 1706–1717 (nous), Saturnus = nous + 1, horloge décalée de 22 900 ticks.
Observation de l'outil :

- Les deux comptes DMA diffèrent à 1710, 1712 et 1716 (1410/3618 chez nous, 1538/3490 chez Saturnus, somme égale : 5 028), pas à 1714 ; le même décalage de 128 octets (4 commandes) passe d'une liste à l'autre.
- Le journal des pointeurs montre l'origine : sur la trame 1707 les 15 premières écritures ont les mêmes valeurs et les mêmes temps (à ±400 ticks près, dérive intra-trame de −1 100 ticks qui revient à 0 à chaque trame), puis la 16e diffère : la liste A avance de 0xC0 chez Saturnus (`060dc520 → 060dc640`) contre 0x60 chez nous (`→ 060dc580`), et la liste B de 0x180 contre 0x120. Un même objet émet donc un nombre de commandes différent dans A et B. Même schéma à 1709 et 1711.
- Le temps ne décide pas : l'écriture divergente arrive 4 000 à 6 000 ticks après la précédente des deux côtés, sans interruption entre les deux ; c'est une décision sur des données (état d'un objet de la scène).
- Capture RAM complète à 1697 (`desync … --offset-b 1696 --ranges`) : 10 584 octets de `wram` diffèrent déjà (hors zone bruitée `1d00-2000`), presque tous par un petit écart (0x78/0x7a, 0x0b/0x0d, 0xc9/0xc5 : compteurs d'animation décalés de 1 à 4 unités) ; mêmes octets « constants » que ceux notés à 8 330 (`c8f94`, `c9068`, `d1c33…`). L'état divergeait donc bien avant 1707, ce qui rejoint la capture de 981 (516 octets, décalage de phase autour du fondu du titre).
- Les pc des écritures `memw` de Saturnus ne sont pas ceux de l'instruction écrivante (mêmes écritures à des pc différents des nôtres) : ne pas comparer les pc de ce journal.

Conclusion de travail : la cause racine est le décalage de phase de 1–2 trames autour du fondu du titre (981), qui décale les compteurs d'animation ; les tailles de listes, la boucle d'attente 1717, puis le compteur de coups du boss en découlent. À traiter : l'évènement à l'origine de ce décalage à 981 (durée du fondu ou chargement CD du titre).

## Bissection RAM complète avant 1697 : premiers octets divergents à 489 (2026-12-20)

Dumps forcés (`DEEPEEL_DUMP_AT`) à 503, 510, 600, 800, diff `wram` par `desync … --offset-b <première trame A − 1> --ranges --ignore wram:0x1d00-0x2000`. Observations de l'outil :

- Trame 489 : 5 octets seulement (`06000348..b` : ff / fc ; `06000a02..07` : 08 / 30). Trame 497 : 36 octets (zone `06066260`, `062b7`, `0666e5c`, `070c97`). Trame 593 : ~20 octets (`062cf`, `066e63`, `0671a3..cb`, `067295`, `070c97/af`). Trame 793 : ~25 octets, dont `0c8f94`, `0c9068` (0x15 / 0xfb).
- Journal `memw` des mots `06000a00`, `06000a04`, `06000348` de 0 à 500 : 1 758 écritures de chaque côté, valeurs identiques, horloge relative stable ; les octets de 489 sont donc des variables d'état d'interruption (phase dans la trame), pas des données de jeu.
- Journal `memw` de `060662cc`, `06066e60`, `0606719c`, `06067294` de 0 à 600 : première différence à la trame 500 (nous) = 503 (Saturnus) ; c'est la même écriture (`060662cc` ← 0xaf) mais nous la faisons une trame plus tôt (500 contre 502/503 selon le côté). Les compteurs d'animation `060662cc`/`06066e60` passent donc d'une valeur à l'autre à des trames logiques différentes dès ~500 : décalage de phase d'une trame (même ordre de grandeur que le pic de 495 déjà connu).

Suite : relier l'écriture `060662cc` du code `0606f210/0606f246` (côté Saturnus ; `0606fda2` côté nous, pc +4 de délai de saut) à la trame d'interruption qui la déclenche, et chercher pourquoi la phase d'un compteur de trame diffère à 500 (fondu de 495).

Complément (2026-12-20) : journal irq/exc/dma de 489 à 505 : un seul évènement des deux côtés (vecteur 0x0b, ours f=493 t=221 753 056, Saturnus f=494 t=221 730 557 ; écart 22 499 ticks, compatible avec le décalage d'horloge constant de 22 900). Les interruptions sont donc alignées ; l'avance de l'écriture `060662cc` (≈ une trame, 552 k ticks à 500) vient du fil du jeu entre deux interruptions (boucle de copie de structures `0606fd88`), pas d'une interruption manquée. Piste suivante : journal `memw` sur les compteurs de trame du jeu (autour de `0600034b`, `06000a02`) et sur le registre SCU/SMPC lu par la boucle d'attente de vblank, pour voir quelle lecture matérielle fait sortir chez nous une trame plus tôt.

## Cause trouvée : les lectures « cache-through » de la RAM de travail étaient gratuites (m0boy 5f17b6c, 2026-12-20)

Le journal `regr` de 493–498 montre la routine BIOS `0x054a..0x0570` : une boucle de 1 024 lectures `mov.l @r1,r0` à pas de 0x400 depuis `0x26000000` (HWRAM non cachée, mirroir `0x2…`), puis le sondage de TVSTAT. Entre l'écriture SCU `05fe00c4` et la première lecture de TVSTAT : 5 127 ticks chez nous contre 13 385 chez Saturnus. Dans `read_bus` (sh2.c), le coût de bus (`cache_read` → `bus_occupy`) n'était appliqué qu'aux adresses `< 0x20000000` ; une lecture de HWRAM/LWRAM par le mirroir non cacheable passait sans coût (alors que Saturnus `MemReadRT` fait payer 7 horloges). Corrigé : les accès à la RAM de travail par le mirroir `0x2…` paient `wram_access_cost`. Même boucle ensuite : 13 319 ticks contre 13 385.

Vérification (observation de l'outil, watch `--diverge-pct 5`, 10 600 trames, run w97) : plus aucun écart ≥ 5 % de 1 382 à 10 240, donc le boss (8 530–8 800) est passé. Restent trois alertes : 755 (15,8 %), 1 381 (10,4 %) — flashs isolés, à analyser — et 10 241 (24 %, ours 352×224 contre 352×240 : fin de film, le changement de résolution déjà connu). Ce correctif de fidélité est dans m0boy (pas dans le patch de compatibilité). Les anciens diagnostics de 489/500/1707 (compteurs d'animation décalés, listes VDP1) étaient des conséquences de ce décalage de phase.

## 2026-12-20 — alignement du film Saturnus 2.2.1 automatique et faux « boss passé »

- **Profil automatique.** Un film Saturnus 2.2.1 (résolu par TASVideos, en-tête `Core Saturnus` / `emuVersion Version 2.2.1`) reçoit automatiquement `DP_TAS_PAD_SHIFT=1` et `DP_TAS_PAD_SHIFT_FROM=auto` dans `emuprofile.c`. Le décalage démarre à la trame où le vrai BIOS atteint l'entrée IP du disque (`dp_saturn_game_entry_frame`) ; il ne décale donc pas les touches du BIOS (un décalage global cassait la séquence BIOS dès 141). Watch de contrôle 1 600 trames sans variable d'environnement : pas de divergence, écran Sonic Team skippé.
- **Le « boss passe » de `w97` était un faux négatif.** `ref_latched` restait armé après la divergence de 1 381 et masquait celle du boss ; `w100` forcé montre 8 620 / 8 730 / 8 765 à 79–89 %, et `w102` (décalage appliqué) rediverge à 8 530 (5,57 %).
- **Comparaison correcte.** Le candidat est en retard d'une trame sur Saturnus : comparer A trame F à B trame F−1, désormais directement avec `deepeel desync A B --lag-b 1`. Avec cet alignement, la WRAM est quasi identique jusqu'à ~1 721 puis la première divergence persistante réapparaît à la trame 1 722 sur `06066f6f..06070c93` (drapeaux de la boucle d'attente déjà vus vers 1 717) ; le coût des lectures RAM n'avait donc pas réglé le boss.

## 2026-12-20 — Horloge SH-2 : lecture BIOS, entrée d'exception, écriture cache directe, pipeline d'interruption

Analyse des traces au cycle (0–12 puis 300, 1715–1716) contre Saturnus 2.2.1 après les correctifs VDP1/cache RAM précédents :

- **Lecture BIOS/miroir non facturée** : dans `read_bus`, les lectures cache-through de la ROM BIOS et du backup RAM ne passaient pas par `cache_read` et ne payaient donc pas le temps de bus de `MemReadRT`. Ajout de `rom_or_backup(addr)` à la condition de cache-through ; le coût explicite du backup déjà présent est neutralisé quand `bus_cache` est actif. Les premières divergences de la trame 0 (dont la lecture littérale BIOS `0x20000384`) disparaissent.
- **Écriture directe du cache (région 3)** : `MemWriteRT` fait un `timestamp++` supplémentaire avant de fixer `MA_until = timestamp + 1` ; `direct_cache_write` l'ajoute maintenant (`extra_cycles += 1`).
- **Entrée d'exception** : l'entrée d'interruption Saturnus coûte 2 états, empile SR et PC avec les incréments de timestamp, lit le vecteur puis exécute `Branch<false>` (deux FetchIF avec la règle de parité bit 1 sur `MA_until`). Implémenté dans `sh2_exception_entry` et utilisé par IRQ/NMI ; les coûts d'entrée (8 ticks + attentes éventuelles) et l'ordre des écritures pile/vecteur suivent le modèle de référence. L'entrée d'exception reste à porter aussi sur le chemin address-error (`addr_err_pending`, encore à 5 fixes).
- **Latence du pipeline d'interruption** : Saturnus capture `EPending` dans `Pipe_ID` lors du `DoIDIF` de l'instruction précédente ; une interruption devenue disponible après cette capture laisse donc exécuter une instruction de plus avant la prise. Ajout d'un bit `irq_pipe` par côté SH-2 (sérialisé/swappé avec `irq_hold`) : la décision de prendre l'IRQ utilise `irq_pipe`, la capture normale se fait au début de l'instruction (ou masquée pour les opcodes `INTDIS`), `RTE` capture après restauration du SR et les branches/chaînes propagent le bit. `chain()` s'arrête si `irq_pipe` est armé. La trace de la trame 300 montre désormais l'exception à la même instruction que Saturnus (auparavant une instruction trop tôt) ; les trames 0–10 (≈1,54 M d'instructions canoniques) restent identiques hors VBR.
- **Limite restante du modèle de trace** : la trame 1715 montre encore un écart d'ordonnancement autour de l'IRQ VBlank-out (`0x41`) et des marqueurs `0x606c05c` malgré 66/66 états de marqueurs égaux. L'écart de coût cumulé d'une trame est faible (quelques dizaines de ticks) mais la phase du programme dans la trame dérive de ~1,9 k cycles à 1715. L'écart de phase des fenêtres de trace (`state.frame` incrémenté au wrap vidéo côté nous, `ref_current_frame` au retour de `FrameAdvance` côté Saturnus) et le rebasage des timestamps Saturnus à chaque FrameAdvance compliquent la comparaison directe ; ne pas confondre le décalage de phase de fenêtre avec un écart de coût par instruction.
- **Piste testée et écartée pour l'instant** : reproduire le rebasage Saturnus (`ref_epoch = max(CPU, bus)` aux retours FrameAdvance) et faire les arrondis `(t+4)&~3` / `(MA+11)&~1` dans ce repère local. L'idée reproduit les premières trames mais dérive encore d'un cycle vers la trame 9 (les retours de `FrameAdvance`/`end_ts` de Saturnus varient de quelques cycles selon l'overshoot d'instruction et les changements de mode VDP). Non conservé dans m0boy.
- **Validation du boss** : capture DSY complète fraîche `cand_pipe_9105.dsy` (`DP_TAS_PAD_SHIFT=0`, BIOS US 1.00a, `DEEPEEL_SAT_CART=backup`) comparée à `watch_saturn.satref.dsy` avec `--lag-b 1` : les différences persistantes restent `+c8f94/c9068` depuis 705 (lecture FRC), `+ffc77/ffc6f` vers 1496, `+66f6f..73/66fc7/66fcf` depuis ~8369. Le compteur de coups du boss diffère toujours (premier écart d'écriture ~8489) : ces correctifs d'horloge SH-2 sont nécessaires mais ne suffisent pas à éliminer la désynchronisation du boss. Les octets `+662c4` et la zone `06066fc4` restent les premiers témoins de phase à instruire ; la piste prioritaire est la dérive de phase CPU/évènements de ~1,9 k cycles et/ou l'écart de lecture FRC à 705.

## 2026-12-20 — Bilan détaillé de l’enquête horloge SH-2, preuves et pistes restantes

### État du dépôt au moment de ce bilan

- `m0boy` : **modifications non commitées**, uniquement
  - `targets/saturn/runtime/sh2.c` (+90/−23 environ) ;
  - `targets/saturn/runtime/saturn.h` (+2 : `irq_pipe` par côté SH-2).
- `memscan` : la présente documentation est ajoutée à `docs/platform/saturn/SYNC.fr.md` ; les travaux non liés (GPT) dans `src/`, `tests/`, etc. n’ont pas été touchés.
- Aucun commit n’a été fait dans `m0boy` : la validation complète du boss **échoue encore**.
- Le binaire `/run/media/m/Windows/deepeel-data/build-head/deepeel` a été reconstruit avec ces modifications. La build de tests propre n’a pas été refaite (`build-head` est configuré sans tests) ; `build-head` compile sans erreur.

### Correctifs réellement présents dans `sh2.c` à la fin de l’enquête

1. **INTDIS / transferts de registres** :
   - `OPF_INTDIS` est calculé par `sh2_is_intdis` et posé pour STC/STS/LDC/LDS et formes `.L` ;
   - `irq_hold` n’est plus utilisé pour retarder les IRQ (le champ reste dans les structures pour compatibilité de format, mais le pipeline utilise `irq_pipe`) ;
   - `sh2_is_dly_special` couvre les mêmes opcodes sauf `LDS.L` (`0x4006`) ;
   - `LDC.L` reçoit `+2` cycles (`timestamp++` avant et après `MemRead`), `STC.L` `+1` après `MemWrite` ;
   - le masquage de `dly_adjust` et le calcul de cycles natifs/interprétés utilisent le bon champ.
2. **Lecture BIOS / backup en cache-through** :
   - dans `read_bus`, la condition de `cache_read` inclut `rom_or_backup(addr)` pour que les lectures BIOS et backup via miroir non cachée paient le temps de bus de `MemReadRT` ;
   - l’ancien coût explicite backup (`width==4 ? 16 : 8`) est conditionné à `!s->bus_cache` pour éviter le double paiement.
3. **Écriture cache directe région 3** :
   - `direct_cache_write` ajoute `extra_cycles += 1` pour le `timestamp++` supplémentaire de `MemWriteRT` cas 3, en plus de `at += 1` avant `MA_until`.
4. **Entrée d’exception IRQ/NMI** :
   - `sh2_exception_entry` émule l’entrée Saturnus : `base` = horloge CPU courante, `extra_cycles` = 1 avant le push SR, 2 avant le push PC, 4 avant la lecture du vecteur, puis `ts = base + 6` et deux FetchIF simulés avec la règle de parité `MA_until` (saut de l’attente si `fetch_pc & 2`) ;
   - le coût retourné inclut l’attente de fetch ; `saturn_flush`/`saturn_devices_tick` est appelé avec ce coût ;
   - `c->sr` est mis à jour avant le calcul du `irq_pipe` suivant.
   - **Reste non fait** : le chemin adresse (`addr_err_pending`) utilise encore un coût fixe `5` et n’a pas été porté sur `sh2_exception_entry` (entrée d’exception différente, vector 9).
5. **Pipeline d’interruption** :
   - nouveau bit `irq_pipe` par côté SH-2 (`SaturnState` et `SaturnSh2Side`), échangé dans `swap_side` ;
   - dans `step_body` non chaîné, `ready_start` capture `saturn_irq_ready` au début de l’instruction si `irq_possible`, et arme `next_pipe` ; la décision de prendre l’IRQ au début de l’instruction suivante lit `s->state.irq_pipe`, pas l’état frais ;
   - les opcodes `OPF_INTDIS` forcent `next_pipe = 0` (masquage d’une instruction, comportement `PART_OP_INTDIS/IntPreventNext`) ;
   - `RTE` capture après restauration du SR ; les slots de délai propagent le masquage `OPF_INTDIS` ;
   - `chain()` / `chainable()` s’arrêtent si `irq_pipe` est armé ;
   - après prise d’IRQ, `irq_pipe` est recalculé avec `saturn_irq_ready` après `saturn_irq_ack` et mise à jour de SR.

### Traces et validations précises effectuées

- **Trame 0 seule, puis trames 0–10** :
  - trace candidate `trace0/o4.ct` puis `trace0/p10.ct` (11 trames) contre `trace0/r11.ct` (Saturnus trames 1–11) ;
  - avec `canon_trace.py` (décodage ROM BIOS, fusion des slots de délai, `pc_ref − 4`), **1 539 088 entrées canoniques** identiques en PC/coût/état hors VBR ;
  - les premières corrections d’exception/cache directe ont fait disparaître la divergence `0x200003ba` (coût écriture cache directe 1→2) et `0x200003bc` (3→2).
- **Trame 300** :
  - avant pipeline, la première divergence était une prise d’IRQ une instruction trop tôt (`0x20011254` vs `0x20011256`) ;
  - avec `irq_pipe`, la prise d’IRQ tombe à la **même instruction** que Saturnus ;
  - la trace `trace300/o9.ct` reste ensuite très proche (coûts d’entrée d’exception 8 ticks, handler `0x6000846`), avec de petits écarts d’attente de fetch (`0x6000848` 4 vs 3, `0x6000900` 7 vs 5) liés à l’état `MA_until` et à la phase d’horloge frame-locale.
- **Trame 1715/1716** :
  - `trace_fix3_1716/o9.ct` (avec pipeline) contre `rally-watch/n49/ct1716/r.ct` :
    - marqueurs `0x606c05c` : 66 chez nous, 66 chez Saturnus, **66/66 états égaux** ;
    - 6 intervalles de marqueurs diffèrent encore par le coût/le nombre d’instructions ;
    - premier écart de séquence dans l’intervalle 2 à `0x60682a8` : chez nous `d=1`, chez Saturnus `d=8` (entrée d’exception) ;
    - le PC `0x60682a8` correspond à `LDS.L @r15+,pr` (opcode INTDIS) ; Saturnus y prend l’IRQ VBlank-out `0x41` déjà en attente, nous ne l’avons pas encore (debug : `pending=0x84` sans bit 1, `scu_isource=0`), puis nous la prenons plus loin (`0x606f064` dans la trace o9, coût cumulé +~1 400 cycles dans le parcours).
- **Debug IRQ sur la trame 1715** :
  - à `0x60682a0..0x60682ae`, `irq_pipe=0`, `irq_possible=0`, `saturn_irq_ready=-1`, `irq_pending=0x84`, `scu_isource=0`, `ims=0xffffd7fc`, SR passe de `0x1f1` à `0x101` après `LDC r0,SR` à `0x60682a4`, puis `0x1f1` après RTE/retour.
  - Le vecteur `0x41` est SCU source 1 (VBlank-out) ; `0x4d` fin de dessin VDP1, `0x40` VBlank-in.
- **SCULOG Saturnus** (run référence 1717 trames, `REF_SCULOG=1`) :
  - source 1 (`w=1`) assertée à `t=14560` (et suivants 14561/14564 selon frames) dans le repère temporel Saturnus local ;
  - source 0 (`w=0`) assertée à `t≈424060` ;
  - source 2 (HBlank) toutes les lignes (≈1 708/1 820 ticks) ;
  - le modèle candidat `saturn_devices.c` déclenche bien source 1 à `out_lines*line` (8 lignes = 14 560 ticks en 320/352 point, VRes correspondant) et source 0 à `vblank_line*line`, donc les **phases locales** des sources concordent avec SCULOG.
- **Écart de fenêtres de trace / phase programme** :
  - la fenêtre `DEEPEEL_SAT_CYCLETRACE=1715:1715` commence à `pc=0x606837e` (frame candidate), la fenêtre Saturnus 1716 à `pc=0x606b144` ;
  - au marqueur 2, coût cumulé depuis le début de fenêtre : candidat 12 007 ticks, Saturnus 13 876 ticks → **écart de phase programme ≈1 869 cycles** ; ce n’est pas un écart de coût par instruction mais une rotation de phase dans la trame ;
  - la source VBlank-out tombe dans le repère Saturnus à 14 560 ticks (après son origine de fenêtre) ; dans le repère candidat, la même source arrive à 14 560 ticks après le wrap `video_phase`, mais le programme candidat y est à un autre endroit (capture au PC `0x606f064` au lieu de `0x60682a8`), ce qui explique la prise d’IRQ à un PC différent.
- **Évènements IRQ/DMA frames 1701–1718 (logs existants)** :
  - ex. vecteur `0x41` : candidat f1715 t=806 696 969 pc `0x606fd0e` (ancien log o6) ; Saturnus f1716 t=806 667 256 pc `0x60682a8` ; écart absolu ≈29 713 ticks, cohérent avec l’offset d’horloge global (~30 000 ticks à cette époque dans nos runs) mais le PC diffère à cause de la phase programme ;
  - délai `0x41→0x4d` : candidat 152 220 ticks contre Saturnus 152 667 f1716 (écart 447) ; docs précédentes avaient mesuré 149 303 vs 152 667 sur un autre run/paire de trames (écart 3 364) ;
  - les sommes de coûts des listes VDP1 restent égales ; le problème n’est pas le coût VDP1 mais la phase du CPU/des interruptions.

### Capture DSY complète fraîche

- Fichier : `/run/media/m/Windows/deepeel-data/cand_pipe_9105.dsy` (218 Mo, 9105 trames, `--dsy-no-image`, `DP_TAS_PAD_SHIFT=0`, `DP_TAS_PAD_SHIFT_FROM=auto`, `DEEPEEL_SAT_CART=backup`, BIOS US 1.00a).
- Comparaison : `deepeel desync cand_pipe_9105.dsy .../w102/watch_saturn.satref.dsy --domain wram --lag-b 1 --persist 200 --until 8600 --ignore wram:0x1d00-0x2000 --ignore wram:0xdc000-0xec000`.
- Résultat persistant (identique au fond aux captures précédentes) :
  - `since f705  +c8f94..c8f95` (2 octets) ;
  - `since f705  +c9068..c9069` (2 octets) ;
  - `since f1496 +ffc77` ; `since f1498 +ffc6f` ;
  - `since f8195 +ffedb` ; `since f8218 +ffeda` (nouveaux octets selon run/timing) ;
  - `since f8369 +66f6f..66f73` (2 octets) ; `+66fc7` ; `since f8372 +66fcf`.
- Diffs ponctuels :
  - f1721 : ~6 207 octets (dont `+2002..+2223` 537 octets, `+662c4..cf` 2 octets, etc.) ; f1722 : ~1 095 octets (`+c69a..c6f7`, `+cd54..ce27`, …) ;
  - f8489 : 21 octets persistants à ce point (`+662c4` 1 octet, `+66f6f..73` 2 octets) ;
  - f8490 : 566 octets (`+c69a..c727`, `+cd62..cd7c`, `+cd95..cdad`, …) ;
  - f8600 : ~4 926 octets.
- Le compteur de coups du boss (`060d145e`) et l’état associé divergent toujours à partir de ~8489 ; la séquence de défaite/timeline n’est pas déclenchée côté nous.
- Conclusion : les correctifs SH-2 (pipeline IRQ/exception/cache/BIOS) sont nécessaires et améliorent l’alignement fin (trame 0–10, placement d’IRQ trame 300), mais **ne suffisent pas** à éliminer la désynchronisation du boss.

### Pistes et hypothèses examinées

1. **Rebasage des timestamps Saturnus (testé, retiré)** :
   - Saturnus remet ses timestamps CPU/bus/périphériques à zéro à chaque retour de `FrameAdvance` via `RebaseTS(end_ts)` / `SH7095_mem_timestamp -= end_ts` / `AdjustTS(-end_ts)` ; `end_ts = max(CPU.timestamp, SH7095_mem_timestamp)` inclut l’overshoot d’instruction au franchissement de l’évènement de sortie de trame (ML exit).
   - Les arrondis `SH7095_mem_timestamp = (mem + 4) & ~3` (écriture WRAM haute) et `MA_until = (MA + 11) & ~1` (FRT/WDT $FE00–$FE1F) dépendent donc de la phase locale modulo 4/2, pas de l’horloge absolue candidate.
   - Implémentation temporaire : champs `ref_epoch`, `ref_next_exit` dans `SaturnState` ; `sat_round4`, `sat_round2_plus11`, `ref_epoch_update` dans `sh2.c` ; `saturn_ref_exit_phase` dans `saturn_devices.c` (calcul de `VCounter == VTimings[PAL][VRes][VPHASE_TOP_BLANKING] - 1` au HSYNC, `hsync = 347/375 *4`, lignes VRes/PAL) ; mise à jour sur `eff=max(CPU,bus_until)` aux fins d’instruction.
   - Résultat : trame 11 toujours en écart ; les époques de rebasage candidate valaient 433 481, 882 685, 1 331 889, …, 4 027 108, 4 476 312, 4 925 516 alors que les sommes `end_ts` Saturnus attendues (reflog `REF_FRLOG/REF_CYCLES`) donnent … 4 027 107, 4 476 311, 4 925 515 : **dérive de +1 cycle** à partir de la 9e sortie (probablement overshoot/arrondi et changements de mode VDP dans `end_ts` Saturnus). L’essai n’a pas été conservé ; le code a été restauré à l’état « pipeline seul ».
2. **Écart de phase fenêtre de trace vs écart réel** :
   - les marqueurs de boucle `0x606c05c` peuvent coïncider en état alors que les fenêtres de trace commencent à des phases différentes (wrap `state.frame` candidat vs `ML exit` Saturnus) ; les différences d’intervalles autour d’IRQ/VDP1 peuvent donc être amplifiées par le choix de fenêtre. Il faut ancrer les comparaisons sur un évènement commun (IRQ/DMA/VBlank) et non sur la première ligne de la fenêtre.
3. **FRC et phase du jeu** :
   - les octets `060c8f94/060c9068` divergent dès la trame 705 (valeurs FRC différentes, 0x02b3 vs 0xf686 dans un run antérieur) ; le modèle FRT est cohérent mais le jeu lit le FRC à un instant logique/une phase différente ;
   - ces lectures alimentent des compteurs/randomisation d’objets ; la divergence de phase des boucles d’attente (`06066fc4`) à 1717, les choix de listes VDP1 à 1707+, puis le compteur de coups du boss en découlent chronologiquement.
4. **IRQ/VDP1** :
   - les coûts de rendu VDP1 sont égaux ; le délai VBlank-out→fin de dessin diverge par la phase d’exécution CPU/IRQ, pas par le coût de la liste ;
   - `vdp1_event` reçoit maintenant l’attente planifiée exacte (correctif précédent `1b95795`) et le walk VDP1 est identique.
5. **Pistes non encore traitées** :
   - porter l’entrée d’exception adresse (vector 9) sur `sh2_exception_entry` (coût actuel fixe 5) ;
   - reproduire exactement les rebasages/overshoots Saturnus (`FrameAdvance`/`end_ts`, `RebaseTS`, `AdjustTS`) sans dériver d’un cycle ; c’est la piste la plus directly liée à l’écart de phase observé ;
   - vérifier la prise des IRQ SCU latching (`scu_isource`) autour de 1715–1716 : Saturnus avait `0x41` en attente à `0x60682a8`, nous non ; comprendre si cela vient de la source (assertion SCU à t14560) ou d’un acquittement/clear IST antérieur ;
   - comparer les écritures `memw` de `06066fc4` et le compteur de boucle à l’identique en ancrant les deux traces sur l’IRQ `0x40` ou `0x41` ;
   - remonter la lecture FRC trame 705 : vérifier la remise à zéro FRT et l’instant exact de lecture des deux côtés (fait déjà partiellement avant ce run, mais la phase a changé depuis les correctifs cache/BIOS) ;
   - rejouer un watch complet après correction de phase, avec capture DSY fraîche, avant de commiter m0boy.

## 2026-12-20 — NiGHTS 3810M, fin de lecture CD et défaite du boss

### Diagnostic et expérience causale

Film TASVideos 3810M, jeu 2080, BizHawk 2.2.1, 69 997 trames vérifiées avec `deepeel tasdb emu`. BIOS US 1.00a, cartouche backup. Observations de rejeu sur cette machine. Les modifications SH-2 non commitées décrites plus haut restent présentes et inchangées.

- Les comparaisons de WRAM à trames **égales**, sans `--lag-b`, montrent les mêmes compteurs en `060ffc00..0f` à 8488. Les palettes `060ca240/ca600/ca800` sont remplacées une trame plus tôt dans la référence. Les coordonnées se rejoignent vers 8510. La pile conserve cependant le décalage de la boucle principale. Le jeu initialise explicitement `r7` à 20 (`e714` à `0602ec1c`) et le décrémente à `0602ec24` après chaque appel. À 8494 la référence attend déjà dans `06004bde`, le candidat y arrive à 8495.
- Avec les traces initiales A 8511–8514 et B 8512–8515, `deepeel desync cyclediff A.ct B.ct --probe 0602ec24:0602ec28 r7` donne 3 contre 2 au premier passage. Avec A 8487–8490 et B 8488–8491, `--probe 0603048a:0603048e r0` donne au troisième passage `04db0000` contre `01000000`. Le second PC tient compte du pipeline de Saturnus.
- Le pointeur de décompression `060671c8` situe le changement de phase. À 8369 le candidat est en avance de 526 octets. À 8375 il est encore à `00200000` contre `00201ba4` pour la référence. À 8482 il atteint `00299e5c` contre `0029aa94`. Les différences liées au FRC à 705 ne suffisent donc pas à expliquer le combat.
- Le journal DSY `cdlog` montre le Play `1080 062a 0080 0001`. Le premier secteur livré termine la lecture. Le modèle précédent attendait deux périodes d’inactivité de 187 065 horloges CD avant PEND. Dans `cdb.cpp` de Saturnus, le lecteur relit le secteur de fin, réarme le rapport court à chaque tour et signale la fin au troisième rapport. Deux rapports successifs sont séparés de 75 264 horloges CD en double vitesse. Le prochain Play `1080 0640 0080 0094` part à la trame DSY 8370 après correction, contre 8371 avant.
- Contre-épreuve avec une sauvegarde temporaire du candidat **avant correction**, prise avant la trame 8361. Modifier seulement le traitement CD à partir de cette sauvegarde rétablit les trois coups et la défaite au bon moment. La livraison se produit au tick 3 991 619 743, BUSY à 3 991 664 670 et PEND à 3 992 046 491 dans cet essai. Aucun recalage du SH-2, du FRC ou du film pendant le combat.

### Portée du correctif

Dans `m0boy/targets/saturn/runtime/saturn_cd.c`, le chemin Saturnus d’une lecture de données terminée dès la sortie du seek, lecteur en rotation, arme BUSY au premier rapport et PEND au bout de 17 712 horloges CD puis deux périodes de secteur. Les deux échéances partent de la livraison. Le code sépare le dépassement du seek et compte aussi le pas qui franchit BUSY. Le bit de suivi de fin de lecture est distinct du bit EFLS. Aucun numéro de trame, FAD particulier ou identifiant de jeu dans le correctif.

Le chemin des flux de plusieurs secteurs conserve son ancien modèle. Étendre directement le changement à tous les flux a perturbé le passage du titre dans les essais. Les écarts de phase résiduels et le modèle des flux longs restent à étudier. Les quatre attentes périmées du test CD ont été réexaminées (horloge selon le mode vidéo, EHST différé, stabilisation minimale et produit 32 bits de Saturnus). Le test vérifie la même échéance PEND en un bloc, par petits pas et en dépassant le seek.

### Reprise courte et validation finale

Les deux captures DSY4 partent du BIOS et vont à 10 300 trames sur le code corrigé, sans modification des entrées en cours de combat. Les numéros ci-dessous sont ceux des enregistrements DSY, en base 1. La référence longue est `rally-watch/n49/w97/watch_saturn.satref.dsy`. Le verdict est tiré des données du jeu, indépendamment du verrou d’alerte du watch.

| Événement | Saturnus | `DP_TAS_PAD_SHIFT=0` | Profil automatique |
|---|---:|---:|---:|
| Tâche 060c0334 | 8515 | 8515 | 8516 |
| Coups restants 2 | 8607 | 8607 | 8608 |
| Coups restants 1 | 8690 | 8690 | 8691 |
| Coups restants 0 | 8752 | 8752 | 8753 |
| Défaite 060c0934 | 8784 | 8784 | 8785 |
| Bit 0 de 060ffe55 | 8991 | 8991 | 8992 |

Retrouver l’objet par le pointeur de tâche à +0x0c et lire son compteur à +0x1e. Base `060d1440` chez Saturnus et sans décalage, `060d0b40` avec le profil automatique. L’ancien diagnostic à adresse fixe est donc insuffisant. Pour l’appariement exact de ce film utiliser `DP_TAS_PAD_SHIFT=0`, sans `--lag-b`. Le profil global BizHawk 2.2.1 reste inchangé.

Exemple depuis la racine, avec le chemin du disque CUE, du BIOS US et de la référence longue dans les variables correspondantes, après résolution de la publication par TASVideos.

```sh
export DEEPEEL_TASDB="$PWD/build/tasdb"
DEEPEEL_SAT_CART=backup DP_TAS_PAD_SHIFT=0 DP_TAS_PAD_SHIFT_FROM=auto \
  build/deepeel saturn explore "$CUE" --bios "$BIOS" \
  --tas build/tasdb/movies/2080/3810M/*.bk2 --dsy /tmp/obi0.dsy \
  --dsy-frames 10300 --dsy-no-image
build/deepeel desync /tmp/obi0.dsy "$REF" --domain wram --from 8515 \
  --ignore wram:0-0xd145e --ignore wram:0xd145f-0x100000 --ranges
```

Tests ciblés dans `build` réussis (5/5) — `desync_tracecmp`, `saturn_cd_commands`, `saturn_cd_exec_from_disc`, `saturn_cd`, `saturn_mode2`. Dans m0boy, le travail SH-2 est isolé dans `b22d6a8` et le correctif CD dans `d3db72f`.

Comparaison `desync` sans décalage sur les plages isolées. Compteur `+d145e` identique sur les 1 786 trames 8515–10300. Tâche de la chronologie `+d264c..4f` et octet `+ffe55` identiques de 8784 à 10300. La tâche en `+d144c` diffère à 10157, après le combat. Les registres VDP2 `+110..11f` sont identiques de 9780 à 10124, fondu blanc compris. Un écart réapparaît à 10125 sur `+113`. La synchronisation de la suite du film reste à vérifier.

**Watch final terminé sur 10 300 trames** avec `build-nolto/deepeel desync run --watch`, Saturnus 2.2.1, `DP_TAS_PAD_SHIFT=0`, `DEEPEEL_DIVERGE_RELATCH=1`, seuil 5 %. Aucune alerte pendant le combat ni le fondu. Première et unique alerte à **10127**, 13,86 % (10 926 / 78 848 pixels). L’appariement vidéo dynamique du watch reste actif. Bundle de reprise dans `output/nights/output/flight/saturn-20261220-212819-9/diverge-f10127` (5 états, 16 trames DSY4). Journal et synthèses dans `output/nights/obi/`. Prochaine enquête à partir du registre VDP2 `+113` à 10125.

### 21 décembre 2026 — NiGHTS 3810M, sortie du fondu blanc après le boss

Dans Saturnus 2.2.1 (`cdb.cpp`, commande Seek, cible `ffffff`), Pause annule l’IRQ de fin et laisse la tête poursuivre la recherche. Dans le modèle Saturnus de m0boy, une Pause pendant la recherche CD-DA attend désormais le premier rapport court après la prélecture, sans livrer de secteur ni lever PEND. Le test `saturn_cd` couvre aussi le dépassement de l’échéance de recherche de 40 cycles.

Essai intermédiaire depuis un état avant 9781, `DP_TAS_PAD_SHIFT=0`, trames DSY à indice égal. Le premier secteur de données `190` arrive à 9791 (phase 105 975 contre 106 216 dans Saturnus). Le secteur `36e8` arrive à 10100 (225 438 contre 301 770). Le registre VDP2 `+113` bascule à **10128** au lieu de 10125 initialement, contre **10129** dans Saturnus. La WRAM `+ffc00` passe à 01 à 10147 contre 10148. Le jeu manque encore Start+A+B+C à 10162 et ne passe pas à 02 à 10163.

Le rejeu depuis le BIOS sur 10 600 trames confirme le gain de trois trames du correctif CD-DA seul. Il reste deux différences dans le modèle de référence, visibles dans les journaux CD à trame DSY égale (champ `f` de m0boy + 1).

- **710** — Pause pendant une recherche de données répondait immédiatement PAUSE. Le lecteur poursuit maintenant la recherche jusqu’à la prélecture, un secteur avant la livraison, puis attend le rapport court. Le Play `1d8f` revient de 751 à **752** (phase 190 256 contre 189 520 chez Saturnus). Les anciens essais `SEEKTICK` et `SPINADJ` du 19 décembre avaient été retirés. Aucun décalage d’entrée supplémentaire.
- **10116** — après le dernier secteur `370b`, le troisième rapport court déclenche PEND aussi pour une lecture de plusieurs secteurs. La restriction aux lectures d’un secteur de `d3db72f` retardait PEND et le jeu sautait la commande Pause `11ff ffff`. Celle-ci répond désormais BUSY jusqu’au prochain rapport court, même quand le lecteur relit déjà le secteur en pause. On retrouve Pause puis `4800` à 10116, avec un écart de phase résiduel à l’intérieur de la trame.

Les cinq tests ciblés passent dans `build-nolto`. Le test CD couvre la Pause avant et après la prélecture de données, la fin de lecture de deux secteurs et la Pause sur un lecteur déjà en pause, sans nouvelle IRQ PEND ni perte des secteurs en mémoire.

**Validation depuis le BIOS US** avec cartouche de sauvegarde et `DP_TAS_PAD_SHIFT=0`, 10 400 trames. La version nettoyée donne le même DSY4 que le prototype. Comparaison avec Saturnus 2.2.1 aux mêmes indices, sans appariement dynamique, sur **531 trames (9770–10300)**. Les registres VDP2 `+110..11f`, TVMD et l’octet WRAM `+ffc00` concordent sur toute la fenêtre.

| Événement | m0boy | Saturnus |
|---|---:|---:|
| VDP2 `+113` passe à 40 (hex.) | 9796 | 9796 |
| VDP2 `+113` revient à zéro | 10129 | 10129 |
| WRAM `+ffc00` passe à 01 | 10148 | 10148 |
| Après Start+A+B+C, `+ffc00` passe à 02 et TVMD à 0101 | 10163 | 10163 |

Il reste une transition à 2012 au lieu de 2011 sur `+ffc00`. Le jeu revient à 00 à 8208 des deux côtés. L’objet du boss se trouve désormais à `060d0a80` dans ce rejeu, contre `060d1440` chez Saturnus. Son compteur à +0x1e passe à 2, 1 et 0 à 8607, 8690 et 8752. Une comparaison à adresse fixe donnerait un faux écart. La CRAM diffère encore et la VRAM diffère sur sept trames entre 9954 et 9961. Ces mesures portent sur les émulateurs et ne valident pas la suite du film.

**Contrôle vidéo à indice égal**, 10120–10165. La reprise à 9781 avec rendu reproduit les blocs mémoire du rejeu depuis le BIOS jusqu’à 10166. Les 320 × 224 pixels RVB de m0boy sont identiques à la zone active de Saturnus (x = 0, y = 8 dans 352 × 240) sur **44 des 46 images**, dont 10127. Deux transitions se font en cours de balayage chez Saturnus. À 10129, les lignes 0–117 montrent encore l’image précédente (6 466 pixels différents). À 10163, les lignes 0–80 sont encore blanches (25 920 pixels différents). La capture m0boy montre déjà l’état final sur toute l’image. Les images suivantes concordent dès 10130 et 10164. Aucun décalage global à appliquer pour ces différences de rendu. Suite élargie `ctest --test-dir build-nolto -R 'saturn|desync_tracecmp'` réussie (29/29).

### NiGHTS — deuxième boss, watch intégral du 21 décembre 2026

Film 3810M, mêmes réglages. Reprises depuis les sauvegardes du watch
`saturn-20261221-030757-14021`. Attention à la numérotation dans ce rejeu BIOS.
`dp_flight_on_frame` reçoit f−1 après exécution de la trame DSY f. Après
`jump/f30000.state`, la première trame DSY à exécuter est **30002**.
Le fichier SAT1 des entrées a un en-tête de 12 octets puis 6 octets par trame.

| Indice DSY, comparaison directe | m0boy | Saturnus |
|---|---:|---:|
| WRAM +ffc00 passe à 00 | 27768 | 27768 |
| Retour à 01 | 28091 | 28091 |
| Fin du combat, passage à 0d | 29902 | 29902 |
| VDP2 +113 passe à 40 (hex.) | 29914 | 29914 |
| VDP2 +113 revient à zéro | 30231 | 30230 |
| WRAM +ffc00 revient à 01 | 30250 | 30249 |
| Premier incrément de +ffc0e après le palier | 30263 | 30261 |

L’écart visuel stable d’environ 3,4 % signalé pendant le boss reste à expliquer.
À 29002 et 29502 la VRAM VDP2 concorde, mais la CRAM, les registres VDP2 et
la mémoire VDP1 diffèrent. Le compteur +ffc0e a déjà quatre unités d’avance
à 27768. Comparer les instants d’incrément, pas seulement sa valeur.

**Test de la fenêtre d’entrée** depuis le point 30000. Start+A+B+C dure
une trame à 30261. Saturnus passe à 02 à 30262 puis à 03 à 30440. Sur
m0boy, avec le film intact ou cette seule impulsion retardée d’une trame
dans un exécutable de diagnostic, aucun passage à 02 avant la fin du test
à 30455. Avec deux trames de retard, 02 à 30264 puis 03 à 30442. Cela
confirme le rendez-vous manqué. La cause du retard interne reste ouverte.
Aucune modification du film ni du calage dans le dépôt.

### NiGHTS — correction du cache B et du diviseur SH-2, 21 décembre

La séquence vers 30 000 est en fait le troisième passage de fin de combat du
film, après ceux de 9784 et 20639. Deux écarts de timing ont été isolés.

- Dans Saturnus (`sh7095.inc`, `MemReadRT` et `scu.inc`), la lecture de
  données VDP1 en région 0 n’occupe le bus qu’en cas de défaut de cache.
  Le remplissage lit quatre mots longs à 28 cycles chacun. m0boy ajoutait
  28 cycles même sur un succès et comptait 7 + 28 sur un remplissage.
  Le décompresseur relit les octets qui viennent d’être produits en VRAM
  VDP1 (pointeur WRAM +671c8). La fenêtre non cachée reste à 28 cycles.
- Le DIVU donnait son résultat immédiatement. Les lectures du bloc, miroir
  compris, attendent maintenant l’échéance propre à chaque SH-2, selon
  `DIVU_S32_S32`, `DIVU_S64_S32` et `OnChipRegRead`. À 10031, la lecture
  en 06034a1c passe de 3 à 35 cycles comme dans Saturnus. Le rejeu depuis
  le BIOS avec le seul changement de latence retrouve 2011 mais conserve
  le retard à 11284 au lieu de 11283. Le nouveau format de sauvegarde
  porte le numéro 2 pour inclure ces deux échéances.

**Contre-épreuve** sur la même sauvegarde du watch à 30000 convertie pour
le test (deux échéances initialisées à zéro). Avec DIVU seul, commande
`4800` à 30220 phase 285416. Avec la correction du cache B, à 30219 phase
462904. Sans modifier le film, retour de VDP2 +113 à zéro à **30230**,
WRAM +ffc00 à 01 à **30249**, 02 à **30262**, 03 à **30440** comme
Saturnus. Les reprises courtes retrouvent aussi 2011, 10129, 10148, 10163
et 11283. Ces reprises ne prouvent pas la synchronisation depuis le BIOS
jusqu’à 30440 ni la disparition de l’écart visuel de 3,4 %.

## NiGHTS — caméra et changement de décor en cours de trame (21 décembre 2026)

Film 3810M, BizHawk 2.2.1, 69 997 trames selon TASVideos. Reprise depuis
`jump/f27000.state` du watch `saturn-20261221-034306-24819`, sans modifier
les entrées. Le premier enregistrement après reprise est la trame DSY 27002.

- **27770, SH-2.** À 0603188a les deux objets ont la même adresse.
  La division 0/0 sature à 7fffffff. Après décalage et alignement, le
  `mov.w` à 06007c6c lit 1600a602. Saturnus (`sh7095.inc`,
  `ExtBusRead/ExtBusWrite`) transmet 27 bits au bus externe. Le mot lu
  à 0600a602 vaut 3fff. La lecture à zéro déviait l’angle en WRAM
  +2ff34 (02180000 au lieu de 02910000), puis la caméra +ffca4 à 27784.
  Les étiquettes du cache conservent A27 et A28.
- **27930, CD.** La pause `11ff ffff` arrive après le deuxième rapport
  du dernier secteur et avant PEND. Le commit m0boy `716ea69` couvrait
  déjà la nouvelle pause sur lecteur en PAUSE. Pendant la fin de lecture
  en attente, Saturnus (`cdb.cpp`, `COMMAND_SEEK`) annule l’interruption,
  répond BUSY et conserve la rotation. Avec la seule correction du bus,
  +ffc00 revenait à 01 à 28090. La pause corrigée rétablit 28091.
- **28200, VDP2.** À la ligne 190, le jeu change RAMCTL, la carte de
  rotation et RPTA (0002f700 → 0002f730), puis restaure les registres
  pendant le VBlank. La composition Vulkan appliquait la dernière carte à
  toute l’image. Elle lit désormais les registres conservés à chaque ligne
  avant le déclenchement du DMA HBlank. À 28200, l’écart passe de 24 495
  à 113 pixels sur 78 848. Le rendu logiciel reste inchangé.

Comparaison RGB directe avec Saturnus, surface 352 × 224 après retrait
des huit lignes de bord de chaque côté vertical, une trame sur dix.
Avant correction, reprises aux points 27000, 28000 et 29000. Après
correction, une seule reprise à 27000.

| Plage DSY | Captures | Écart moyen avant | Après | Images identiques après |
|---|---:|---:|---:|---:|
| 27010–29970 | 297 | 4,0414 % | 0,0076 % | 244 |
| 27790–28080 | 30 | 3,5674 % | 0,0018 % | 29 |
| 28100–29900 | 181 | 6,0372 % | 0,0093 % | 143 |

La dernière capture RGB de référence disponible est 29970. À 29980,
29990 et 30000, la VRAM et la CRAM VDP2 ainsi que les commandes VDP1
parcourues concordent. La mémoire VDP1 complète diffère encore de
1 305 octets. Ces observations portent sur les émulateurs et sur la
reprise indiquée, sans validation depuis le BIOS.

## Comparer les couches Saturn à une image de référence

Pendant le rejeu, définir `DEEPEEL_SAT_DSY_VDP1_FB=1` et enregistrer avec
`--dsy capture.dsy`. On peut préciser `--dsy-no-image`. La commande
relit `vdp1display`, `vdp2reg`, `vram` et `cram` pour recomposer toute la
largeur vidéo, y compris les colonnes au-delà de 319. Elle utilise le
tampon publié, sans exécuter la liste de commandes suivante.

```sh
deepeel desync saturn-video capture.dsy 1688 1711 ref01700.ppm --crop-y 8 --align
```

Les bornes sont inclusives. Pour chaque trame présente, la commande mesure
la RMSE des composantes RGB sur 255, puis la recalcule sans fonds
(`no_bg`, octet bas de BGON à zéro) et sans sprites (`no_vdp1`, tampon
visible vidé). `bg_pixels` et `vdp1_pixels` comptent les pixels RGB que
chaque retrait modifie. Les effets de composition restent actifs.
Pour isoler le fondu, `no_bg_offset` donne la RMSE après désactivation
des décalages de couleur des plans (bits 0 à 4 de CLOFEN).
`offset_pixels` compte les pixels modifiés par cette opération seule.
Les sprites et la couleur de fond conservent leurs décalages. La sortie
indique les octets bas de CLOFEN et CLOFSL et les mots rouges COAR et
COBR des banques A et B, en hexadécimal.

`rgb_low3` et `ref_low3` comptent les composantes RGB non multiples
de huit dans le rendu complet et la référence recadrée. Une couleur
RGB555 brute donne zéro. Une palette RGB888, un mélange ou un décalage
peuvent légitimement produire des valeurs intermédiaires.

Pour tester un fondu de palette, `--cram-frame N` remplace toute la CRAM
de chaque trame comparée par celle de la trame N de la même capture.
N doit exister et précéder ou égaler la première trame demandée.
Les registres, la VRAM et le tampon VDP1 restent ceux de chaque trame.
Toutes les mesures portent alors sur la recomposition avec cette palette,
y compris pour les sprites indexés. Le fichier DSY reste intact.

La référence est un PPM binaire P6 à 255 sans commentaire. `--crop-y N`
retire N lignes en haut et en bas de la référence. Les dimensions doivent
ensuite correspondre exactement. Le moteur de composition est indiqué
au démarrage (Vulkan si disponible, sinon CPU).

`best_frame` est la première trame de RMSE minimale avant translation.
`--align` compare ensuite les masques de pixels non noirs de cette trame
et de la référence. Les rectangles sont inclusifs, depuis (0,0) en haut
à gauche. `dx` et `dy` déplacent le candidat vers la référence sans
rebouclage. `iou` est le rapport intersection/union maximal (1 pour deux
masques vides). Cette recherche exacte parcourt toutes les paires de
pixels non noirs. La réserver aux silhouettes sur fond noir.
La commande réussit si les mesures aboutissent, même en cas d’écart.

## 27 décembre 2026 · F2 · Premiers écarts entre profils

[Recette F2](JOURNAL.fr.md#27-décembre-2026--f2--traces-des-quatre-profils).
Il s’agit de quatre configurations de m0boy. Aucun émulateur indépendant
ni matériel réel ne départage ces résultats. Le repère `none` sert de base.
Les numéros d’événement et de capture DSY commencent à 1. Le champ `f`
du journal d’événements commence à 0. Le cycle est celui que le runtime
publie au crochet, sans interpolation entre deux événements.

Sur les deux trames de la fixture CD, les trois checkpoints et les quatre
commandes comptées sont communs. `ymir` reproduit tous les champs comparés.
Pour `saturnus`, le premier accès tombe au cycle 27 contre 28 et la lecture
n° 15 de la trace de bus rend `$0FC0` contre `$0FC1` à `$25890008`.
Pour `yabause`, le sixième événement tombe au cycle 109 contre 108 et
l’accès n° 29 au même registre rend `$0FC1` contre `$0FC0`.
À la deuxième capture, le PC maître vaut respectivement `$0600407A`,
`$06008000`, `$0600407A`, `$0600407E` dans l’ordre du tableau.
Aucune IRQ ni DMA sur cette fenêtre.

NiGHTS USA RE, 60 trames HLE sans manette. Les deux dernières colonnes
indiquent les cycles de la première commande CD et du premier DMA.

| Profil | Premier cycle différent (rang, cycle) | IRQ $41 (cycle, PC interrompu) | Premier accès bus différent (rang) | CD | DMA |
|---|---|---|---:|---:|---:|
| none | cycles 383 et 13665 aux rangs 1 et 4 | 13665, $060030F8 | — | 6564910 | 13121070 |
| saturnus | 1, 359 | 13678, $060030F4 | 32 | 5823502 | 11455482 |
| ymir | 4, 13679 | 13679, $060030F4 | 32 | 5974934 | 12517198 |
| yabause | 1, 407 | 13667, $060030F6 | 34 | 6615913 | 12257321 |

Au premier écart de bus, `none` écrit à `$25FE00A0` et le profil comparé
écrit à `$2010001F`. Les six DMA ont les mêmes PC, sources, destinations
et tailles. La première commande CD vaut partout `$75000000`, émise à
`$0606837E` sauf pour `yabause` à `$0606838C`. Les premiers passages aux
PC `$06004000` et `$060041EE` tombent aux trames 13/28, 12/24, 12/27 et 13/26.

Première fin de trame différente de `none` par domaine. Un tiret indique
l’égalité sur les 60 captures. Les PC sont échantillonnés en fin de trame.
Le son et la vidéo désignent ici les registres et mémoires, sans PCM ni pixels.

| Profil | PC maître | PC esclave | SCSP +$419 | RAM son | Reg. VDP2 +$09 | Reg. VDP1 | VRAM VDP2 | CRAM |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| saturnus | 1 | 13 | 3 | 6 | 2 | 13 | 13 | 24 |
| ymir | 2 | 14 | 3 | 6 | 3 | 14 | 14 | 27 |
| yabause | 1 | 15 | 3 | 19 | 3 | — | — | 26 |

Aucun dépassement du délai de 120 s par capture. Un délai dépassé arrête
l’outil et invalide la capture. Une différence de rang peut résulter d’une
lecture de polling supplémentaire. Avant de modifier le timing, confronter
l’entrée de l’IRQ $41 et les accès qui la précèdent à un oracle indépendant.

### F2 après les corrections SH-2 et SCSP du 27 décembre

Avec deepeel `06b184e6` et m0boy `699d0433`, seuls les premiers écarts
de `vdp2reg` à +$09 (octet bas de HCNT) changent dans les deux rapports.
Sur CD, face à $00, Saturnus passe de $02 à $04 et Yabause de $04 à $08.
Sur NiGHTS, les trois profils passent de $01 à $02 face à $00 aux mêmes
trames 2, 3 et 3. Ce doublement concorde avec le changement de position
des bits de HCNT (verdict 12-02c). Les autres premiers écarts du tableau
restent valables. Cette comparaison ne couvre pas les événements ultérieurs
à chaque premier écart.
