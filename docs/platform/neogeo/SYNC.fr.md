# Synchronisation Neo Geo et état de Top Hunter

**État du rejeu sans profil avec m0boy `df3a0f8`.** Sur Top Hunter,
le HLE US v2 franchit la trame 12 068 sans perdre une trame de jeu
par rapport au BIOS US v2 exécuté dans m0boy. La comparaison s’arrête
à 12 100 sur 43 666. Voir les [résultats détaillés](#top-hunter--la-divergence-à-12-068-disparaît)
pour les écarts résiduels et les contrôles à poursuivre.

## Rejeu initial avec profil

Le TAS Top Hunter NGM-046 [9785S](https://tasvideos.org/9785S) compte
43 666 trames. La base TASVideos identifie BizHawk 2.9.1 comme émulateur de
référence. Le pilote de deepeel capture l’état de son cœur MAME 0.252 en DSY3.
Il utilise le BIOS MVS US v2 et une horloge au 1er janvier 2010 (UTC).
Le rejeu m0boy charge un profil post-BIOS à la trame 560. Le runtime conserve
le BIOS pour les appels ultérieurs. Le profil de démarrage est propre à ce film.

## Diagnostic

- Le premier décalage d’une trame au démarrage venait du timing des opérations
  sur bits en registre. Le profil Neo Geo utilise le timing fixe de MAME.
- À la trame 622, un accès MOVE à la VRAM tombait du mauvais côté d’un
  changement de ligne. Le commit m0boy `a68f822` reporte les écritures MOVE
  vers les registres VRAM à deux cycles avant la fin de l’instruction. En cas
  d’égalité, le changement de ligne s’applique en premier. Les 161 images
  des trames 560 à 720 sont alors identiques.
- À la trame 12 068, six MULU.W prenaient au total 78 cycles de moins dans
  m0boy. La trame 12 069 était le premier décrochage durable. Le commit
  `25fc3bd` applique les 54 cycles fixes de MAME à MULU.W et MULS.W, plus
  le coût du mode d’adressage. Le 68000 générique garde le coût variable
  selon l’opérande.
- Le rejeu complet de 43 666 trames a retrouvé la même progression visuelle
  que BizHawk sur des captures toutes les 100 trames, de 600 à 43 600.
  Neuf captures présentent encore des écarts de 3 à 14 pixels. Dans la
  fenêtre dense autour de 12 069, des écarts ponctuels d’image et de WRAM
  subsistent. La comparaison couvre ces échantillons, avec une fenêtre dense
  en DSY3 autour du décrochage.

Les domaines DSY3 comprennent l’image, la VRAM et les palettes, les CPU et
les RAM, les échéances et écritures différées du LSPC, les positions ADPCM et
les accès bus instrumentés. Les captures BizHawk isolées utilisent le
périphérique OpenAL nul. Voir [Neo Geo MVS](COUVERTURE.fr.md) pour le lancement et
le format des domaines.

## Couverture et livraison PC

La campagne a classé **68,9 %** des 15 466 496 octets hors catégories suspectes.
Cela comprend 2,3 % de code exécuté naturellement, 66,4 % de données lues et
0,2 % de code prouvé statiquement. Ces résultats proviennent de deepeel.
Le PNG est produit à côté de la couverture fusionnée `coverage.bin`.

La première livraison embarquait les régions ROM et utilisait les deux
interpréteurs. Depuis m0boy `3e3897e`, `tools/neogeo/emit.sh` produit le
projet C à partir des débuts d’instruction naturels et forcés de `coverage.bin`.
Pour Top Hunter, il a généré **79 788 entrées 68000** et **4 501 entrées Z80**.
Le pourcentage de couverture inclut les données. Le générateur utilise les
débuts d’instruction et laisse les régions graphiques et sonores en données ROM.

L’émetteur 68000 réutilise le décodeur et les opérations C Mega Drive. Le
dispatch valide l’adresse logique et le mappage physique avant d’exécuter
une instruction. Les lectures continuent de passer par le bus Neo Geo, y
compris quand leur adresse est constante. Les écritures VRAM et interruptions
gardent la cadence du runtime. Le Z80 spécialise son cœur partagé avec les
opérandes décodées et vérifie que l’instruction tient dans le mappage actif.
La RAM exécutable et les entrées absentes ou non traduites utilisent le repli
interprété. Le réglage CMake `M0BOY_NEOGEO_NATIVE_DIR` permet d’utiliser le C
généré dans le runtime, y compris pour un rejeu instrumenté.

Après le chargement du profil à la trame 560, le rejeu natif a exécuté
770 256 098 instructions 68000 compilées et 1 347 888 en repli, soit
**99,83 %** d’instructions compilées. Les 338 109 230 instructions Z80
sont toutes passées par le code compilé. Sur les **431** points comparés
de la trame 600 à 43 600, les images et la WRAM sont identiques au rejeu
interprété de m0boy. La trame 2 000 du démarrage autonome est aussi
identique entre Linux et Windows sous Wine. Un essai avec des entrées
scriptées a aussi produit 1 689 600 paires PCM identiques entre code compilé
et interprété, avec l’empreinte `b08647b10483d062`.

Le profil deepeel pilote la sélection du code invité. Le LTO et le PGO
optimisent ensuite la compilation hôte. Le PGO a pour entraînement les
7 200 premières trames du démarrage autonome, avec la démo du jeu.
Sous Linux, le LTO et le PGO s’appliquent à l’ensemble du code C.
Pour Windows, MinGW applique le PGO de branches au C généré et le LTO
au runtime et au frontend. Le lien Windows avec le PGO et le LTO sur les
mêmes unités échoue dans GCC 16.2.0. Les fréquences de branches sont
exportées par MinGW et importées avec `gcov-tool merge-stream`.

Le LSPC et l’entrée manette sont branchés au frontend SDL2. Le YM2610 fournit
le PCM stéréo, avec les voies FM, SSG et ADPCM. Une comparaison audio
échantillon par échantillon avec BizHawk reste à faire.

## Metal Slug (5776M) : diagnostic du boot

Le TAS [5776M](https://tasvideos.org/5776M) (35 389 trames, BizHawk 2.9.1,
`mslug.zip`). Entrées du film (LogKey BK2, 6+8+8 boutons) :

- trame 288 (rangée 287) : **Service Mode** (port TEST 0x300080 bit 7,
  0xff80 → 0xff00) — no-op côté m0boy (DSW épinglé, BIOS ne le relit pas) ;
- trames 564 et 567 : **Coin 1** (port AUDIO_COIN 0x320000 bits actifs bas) ;
- trame 578 : **2 Players Start** (SYSTEM 0x380000 bit 10, 0xffff → 0xfbff
  pendant une trame) ;
- trame 581 puis en continu : **P1 C** maintenu.

La référence démarre une partie à 2 joueurs à la trame 579-580 (fondu noir
581, mission 1 avec HUD « 1UP=2 / 2UP=2 » à 600). Quatre corrections du
runtime m0boy ont été tirées de la comparaison DSY3 avec la référence :

1. **Assemblage du P ROM (corrigé).** MAME charge `201-p1.p1` avec
   `ROM_LOAD16_WORD_SWAP(0x100000) + ROM_CONTINUE(0)` : la **seconde moitié**
   du fichier va dans la banque basse `$000000-$0FFFFF`, chaque mot 16 bits
   inversé d'octets ; la première moitié monte en `$100000-$1FFFFF`. La
   première heuristique (128 premiers mots à 0x00/0xFF = padding) échouait sur
   Metal Slug : mot parasite `0101` à l'octet 40 du padding → la CPU exécutait
   la moitié 1 byteswappée (fetch `0100`/`fff8` au lieu de `4e71` au PC de
   hand-off `05a868`, cascade d'illegal → crawl BIOS `c131xx`). La détection
   fiable est la **signature cartouche `NEO-GEO\0` à `$100` de la banque
   basse** (octets inversés dans le fichier : `data[half + 0x100 + (j^1)]`) ;
   repli padding sinon. Vérifications au 68k : en-tête NGH `0201`, vecteur
   IRQ1 `00c00426` à `$64`, `4ef9 0000 07cc` vers `$122`, `peek 05a868 = 4e71`
   (`/tmp/ngpeek.c`, compile avec `-I targets/neogeo/runtime
   -I targets/megadrive/runtime -I targets/sg1000/runtime` + libs
   `libm0boy_neogeo_{rom,runtime}.a libm0boy_cpu_z80.a libm0boy_z80_runtime.a
   -lz -larchive` ; `NgMachine` est opaque : inclure `neogeo.c` pour toucher
   `m->state`).
2. **Port SYSTEM (0x380000) (corrigé).** Bit 15 type de matériel (**1 = MVS**
   — le laisser à 0 déclare une AES), bits 12-14 état carte mémoire à 1,
   bits 9/11 (*Next/Previous Game* actifs bas) à 1, bits 8/10 *Start* P1/P2 :
   le bit passe **à 0 tant que le bouton est pressé**
   (`startsel_edge_joy_r`, lecture directe, pas d'edge hardware).
   `m0boy` renvoie `0xfa00 | (~starts & 0x05) << 8 | 0xff` : défaut `0xffff`,
   1P pressé `0xfeff` (bit 8), 2P pressé `0xfbff` (bit 10) — vérifié
   bit-exact vs référence. L'ancienne formule `0x0a00 | … | 0xff` laissait
   bit15=0 (AES) et bits 12-14 à 0 ; le jeu en AES ignore un 2P Start au
   titre.
3. **Octet DIP (0x300001).** Le BIOS euro lit l'octet DIP au boot (c11bca,
   c11b70) et en dérive la branche du test de cadence IRQ ; la valeur MAME
   par défaut reste **0xff** (tout OFF, actif bas).
4. **Boot BIOS et hand-off.** Le boot euro enchaîne des phases pilotées par
   l'IRQ VBLANK (vecteur 0x64 → `c11646`, compteur `$10fee4` par trame) :
   test RAM par tranches, test de cadence IRQ (57-64 trames), checksum, puis
   lancement du cartouche vers la trame 569 de la référence. Le boot BIOS
   complet de m0boy a encore une divergence résiduelle dans la boucle de
   test : la synchronisation passe par le **profil de hand-off**
   (`deepeel neogeo profile ref.dsy 569 profile.bin`, puis
   `deepeel neogeo explore … --boot-profile profile.bin`), la voie établie
   depuis Top Hunter.

### Journal de session (2026-12-07) — état exact après les corrections

**Chaîne d'outils qui marche** (refaire tout dans cet ordre) :

```sh
ln -sf ref.mame-items.tsv output/neogeo/ref-mslug/mame-items.tsv   # si absent
# depuis deepeel 0.529.0, la conversion est intégrée en C (byte-identique au
# script python, qui reste en repli) :
build/deepeel neogeo profile output/neogeo/ref-mslug/ref.dsy 569 \
    output/neogeo/ref-mslug/profile-mslug-569.bin
DEEPEEL_DSY_FRAMES=1200 DEEPEEL_DSY_SNAP=8 build/deepeel neogeo explore \
    /home/m/Téléchargements/mslug.zip --bios /home/m/Téléchargements/neogeo.zip \
    --tas /tmp/bk2/mamuuuut-metalslug.bk2 --boot-profile \
    output/neogeo/ref-mslug/profile-mslug-569.bin \
    --dsy output/neogeo/ref-mslug/oursN.dsy [--dsy-events]
# comparaison trame à trame : /tmp/cmp_dsy.py ref.dsy oursN.dsy <offset>
#    — image = BGRA 4 o/px (320x224x4), PAS RGB 3 o
```

**Résultat actuel (ours6.dsy, après les deux corrections)** : état de
hand-off identique à la référence à f569 (PC `05a868`, écran identique
f569-f578), puis :

- f570 : 4 octets WRAM diffèrent — les pointeurs de callback du jeu en
  `$10F2A4-$10F2B4` (`8662/85d6/…` réf vs `8740/86b4/…` chez nous) et
  `$106EE1`. **La première trame post-hand-off prend déjà un chemin de code
  différent**, tout en dessinant le même écran (les diffs visuelles
  n'apparaissent qu'à f579 : animation du logo, y176-223, écart 5.57 px).
- f579 : la référence **consomme** le 2P Start (`USER_REQUEST $10FD81`
  2→3, crédits 02→00, `$10FDDA-B` remis à 0) ; chez nous le port SYSTEM
  renvoie bien `0xfbff` à la trame du press (vérifié par événements
  `--dsy-events` : READ 0x380000 = `fb` à f579, exactement 2 lectures),
  le miroir BIOS `$10FD99/9F` se met à jour **identiquement** (04→03),
  mais la machine à états BIOS/jeu ne va pas vers USER_REQUEST=3 :
  `$10FDAF` finit à 1 (réf : 2), `$10FDB4` à 0 (réf : 3), `$10FDB0=1`
  (réf : 0). Le jeu reste au titre « PUSH P1 START! CREDITS 02 » pendant
  que la réf est en mission 1 (f590 = compte « 60 », f600 = jeu HUD).

**Hypothèses déjà éliminées** (ne pas re-tester) :

- ROM/BIOS : le romset FBNeo/Geolith de l'utilisateur et `neogeo.zip`
  BIOS sont identiques sha1 aux copies utilisées (`201-p1.p1` = `b888993d…`,
  `sp-s2.sp1` = `4f5ed710…`) ;
- shift d'entrées : `DP_TAS_PAD_SHIFT=1` et `-1` donnent des sorties
  **identiques** à shift 0 (le press à 578/579/580 ne change rien) → le
  problème n'est pas la trame d'échantillonnage de l'entrée ;
- port SYSTEM : après correction, valeurs bit-exact (`syscheck.c` :
  starts=0→ffff, 1→feff, 4→fbff) ;
- le BIOS lit bien le press pendant la bonne trame (événements) et le
  crédit est compté (2 pièces f564/f567 → CREDITS 02 affiché) ;
- `USER_REQUEST` `$10FD81` n'est référencé par aucune constante dans
  `sp-s2.sp1` (accès via base An) — analyse statique BIOS inutile, passer
  par les événements EXEC.

**Détection automatique — `desync inspect --platform neogeo`** (depuis deepeel
0.528.5) : les trouvailles manuelles du journal sont désormais remontées par
l'outil lui-même. Quand une divergence touche une session Neo Geo, `inspect`
(et donc `desync run`, qui passe la plateforme du manifeste) décode les
landmarks BIOS sp-s2 de la page `$10FD80` des deux côtés et les imprime sous la
ligne de divergence : `user_request` ($10FD81, 3 = demande de lancement),
`in_mirror` ($10FD98-9F, miroir des ports entrées), `decision` ($10FDAF-B4),
`countdown` ($10FDDA-B). Si `user_request` diffère alors que le miroir
d'entrées est identique des deux côtés, l'outil conclut lui-même :
« *the press is mirrored identically on both sides but only one consumed it
(3 = start-game request)* ». Vérifié sur les artefacts Metal Slug : à f570
il remonte `wram +f2a4` (pointeurs jeu) avec le handshake BIOS encore
identique ; à f579 il produit exactement le diagnostic manuel du stall du
2P Start. En ligne de commande directe, les flux DSY3 s'alignent d'abord
(`desync pack --snap 1 --aligned` + renumérotation, cf. `/tmp/reframe.py`),
la session `desync run` le fait toute seule.

**Décision BIOS / HLE (cible de la livraison)** : m0boy recompile tout le
code invité ; livrer la ROM de jeu plus un binaire BIOS propriétaire SNK
est incohérent. Le BIOS réel reste le chemin de la **sync** (la référence
BizHawk/MAME exécute `sp-s2.sp1`, et le DSY3 compare la WRAM où vivent les
zones de décision), mais la **livraison** passe par un HLE de contrat :
`neogeo_bios_hle.c` réimplémente uniquement la surface exercée —
échantillonnage des entrées par trame d'IRQ (miroirs `$10FD98-9F`),
machine start/crédits (`USER_REQUEST` `$10FD81`, `RESULT`, décision
`$10FDAF-B4`), et ce que la campagne de couverture montre pour chaque
jeu (deepeel fournit la liste des EXEC/READ BIOS : c'est la spécification
du HLE et la preuve de sa complétude). Validation en deux temps :
BIOS réel vs HLE identiques sur la page contrat et l'image du film,
puis `desync` vs la référence ; ensuite le HLE devient le chemin unique.

**HLE BIOS — implémentation (modèle Saturn)** : `neogeo_bios_hle.c` dans le
runtime m0boy ne livre aucune image BIOS. Deux mécanismes :

- **Démarrage congelé** : l'état intégral que le BIOS officiel laisse à la
  première instruction du jeu est capturé par le BIOS réel
  (`neogeo_host --bios-freeze FICHIER`, format NGB3 : `NgSnapshot` complet
  WRAM/SRAM/ZRAM/palettes/VRAM/CPU/Z80/board) puis compilé en données C
  (`tools/neogeo_bios_freeze.py` → `neogeo_bios_boot.h`). Le boot HLE
  applique cet état bit pour bit — l'état machine au démarrage du jeu est
  *par construction* celui du BIOS officiel, par variante (les 16 BIOS
  MAME de `bios_table`).
- **Services en C** : la table d'appels `$C00402-$C00540` (SYSTEM_INT1,
  SYSTEM_IO, CREDIT_*, CARD, calendar, FIX_CLEAR, LSP_1st, MESS_OUT…) est
  interceptée au fetch d'instruction (`MdTrace.handled`, posé par
  `main_start`) — les mêmes adresses d'entrée sur tous les BIOS SNK, les
  variantes différant par capacités (MVS/AES/calendar/CD). Le reverse du
  handler VBlank réel (sp-s2, `$C11646`) a montré que le BIOS ne jsr'd
  jamais de pointeur jeu : tout passe par la zone contrat WRAM (`$10FD80`
  handshake, `$10FD81` user_request, `$10FDAF` décision, `$10FDDA`
  compte-crédits BCD, miroirs `$10FEDC-DF`) et par la pile du jeu.

**Garantie intégrale** : `neogeo_host --bios-check N` boot le BIOS réel
depuis le reset (déterministe) et le HLE depuis l'état congelé, fait
avancer les deux machines N trames et compare les `NgSnapshot` octet par
octet (jusqu'aux résidus de pile et aux compteurs BCD de la backup RAM) ;
l'objectif est N=2000 trames bit-identiques, par variante de BIOS.
mslug n'appelle jamais la table d'appels directement (aucun `jsr $C0xxxx`
dans le P ROM) : ses appels BIOS passent par des pointeurs en WRAM — les
mêmes entrées interceptées.

**Prochaine piste (pas encore creusée)** : ~~la divergence f570 sur les
pointeurs `$10F2A4+`~~ **résolue** (les corrections SYSTEM des sessions
précédentes ont aussi supprimé celle-ci) ; sur `ours8.dsy` (0.529.0,
`/run/media/m/Windows/deepeel-dsy/`) la WRAM de f570 est **identique** à la
référence. Bilan de la re-mesure (analyses d'événements `/tmp/ngbios/evdump.py`,
capture événementielle DSY1 `ours-ev2.dsy` f569-640) :

- la lecture de `$3C0008`/`$320000` en f570-571 est **absente** des deux côtés
  (hypothèse « compteur LSPC/RTC » éliminée) ; l'IRQ1 tombe à phase 32/202752,
  ce qui est correct (MAME arme l'IRQ1 au scanline `control>>8`, 0 par défaut) ;
- la page contrat BIOS (`$10FD81` user_request, `$10FDAF-B4` décision,
  `$10FDDA` compte-crédits) est **identique** f578-600 : le 2P Start est
  désormais consommé (le stall du journal ci-dessus est dépassé) ;
- **images 306/317 échantillons identiques de f569 à f1200** (avant :
  82-89 % de pixels divergents à f600-840) ;
- divergence résiduelle : `$10F275` (réf `0x18` vs nous `0x14`) **n'est pas un
  compteur de jeu**. `DP_NG_WATCHW=10F275` montre l'écrivain : le gestionnaire
  VBlank du BIOS à `$C1165C`, `movem.l d0-d7/a0-a4,-(a7)`, avec `A7=$10F278`.
  L'octet est donc un registre sauvegardé sur la pile du BIOS, décalé par la
  phase exacte de l'interruption. Avec la règle d'état TAS (pile exclue), la
  comparaison à la trame 730 donne `A f730 / B f730: wram=0` :
  `deepeel desync ref-730.dsy ours.dsy --domain wram --offset-b 729
  --ignore wram:f274-f2ff` donne `A f730 / B f730: wram=0`. Les callbacks
  `$10F29D-$10F2C9` et `$106EE1`. Le couple `$10D4B2/B3` de la trame 736 est
  une **transitoire d'un seul enregistrement** de la table triée en `$10D4A4`
  (écrivain `$05B298 move.l d1,0(a0,d7.w)`, `A0=$10D4A4`, `D7=$0E`) :
  `01 14` contre `00 24` à f736, puis `01 20` des deux côtés à f735 et f737,
  `01 74` à f738. Aucun écart ne persiste ; ce n'est pas une divergence de jeu
  à corriger mais une valeur de table prise à un autre instant du tri.
  `$106EE1` est aussi une valeur de phase :
  `DP_NG_WATCHW=106EE1` pointe le code `$101FE2 addq.w #1,$106EE0`, une boucle
  d'attente qui incrémente à chaque instruction ; l'octet haut dépend du nombre
  d'itérations avant la frontière. En l'excluant (`wram:6ee0-6ee1`), la trame
  731 concorde aussi ; la trame 736 laisse apparaître `$10D4B2/B3` (01/00 et
  14/24), prochaine divergence de jeu à instruire, hors pile/coupe-temps.
  Les autres callbacks
  SRAM `$D00020-22` (rotation du jeu) ; PC légèrement différent (`0x13690`
  vs `0x13644` à f600, même routine) ;
- image : bandeau haut divergent f583-632 (texte d'intro mission, 3-25
  rangées pleine largeur) et 7 px en f860 (rangées 8-18, col 144-159).
  À creuser : ce que le jeu lit pour `$10F275` (24 vs 20 — compteur de
  coupures raster ou de sous-événements par trame).

**Outillage desync pour le hand-off (2026-12-07)** : `deepeel neogeo explore
--bios-hle VARIANTE` arme le HLE BIOS dans deepeel (aucun état gelé requis côté
outil), et `--bios-key VARIANTE` sélectionne la variante du BIOS réel. Une
capture de boot complète se fait sans plafond d'exploration :

```sh
./build/deepeel neogeo explore mslug.zip --bios neogeo.zip \
  --bios-key euro-s1 --bios-entry sp-s2.sp1 \
  --dsy-boot 282 /tmp/real282.dsy --dsy-events --dsy-no-image
./build/deepeel desync events /tmp/real282.dsy --summary
```

`core_dsy_boot` n'est plus borné par `max_total` (le « 202/282 » venait du
budget global de 5 M pas, pas d'un plafond par trame) ; `DEEPEEL_DSY_MAX_STEPS`
borne les pas par trame (0 = illimité). `desync events --summary` remonte le
hand-off et l'activité BIOS avant de donner la main au jeu : première exécution
cartouche (`f280`, `$0008F6`, cycle 56 752 214 sur mslug/sp-s2), écritures de la
page contrat (`$10FD80`, `$10FD81`, `$10FE8C`, `$3C000C`, `$300001`), palette,
IRQ, banques et comptes par domaine. `--landmarks` liste la première occurrence
de chaque couple (kind, device, domain) et `--exec` filtre les exécutions.
La trace du hand-off extraite de cette capture est dans `/tmp/ho2.txt`
(trames 284–292) ; l'état du HLE et les tâches restantes sont suivis dans
`m0boy/docs/NEOGEO-HLE.fr.md`.

**Formats de romsets** : le chargeur accepte les quatre formes rencontrées —
zip MAME (`mslug.zip`, fichiers plats `201-p1.p1`), zip FBNeo/Geolith
(contenant un membre conteneur `.neo` TerraOnion), `.neo` nu, et répertoire
nu. 20 cartouches de l'utilisateur démarent sans faute sous `--bios-hle` à
320 trames, tous formats confondus ; le comptage d'instructions est
bit-identique entre formats pour un même jeu (mslug ×4, mslugx ×2). Exception
documentée : le `kof98.neo` du set Geolith est un dump P1 de révision
différente (identique sur `$000-$801`, ~93 % divergent ensuite ; P2/S/M/V/C
identiques) — pas un défaut du chargeur. Les sets MAME chiffrés sont rejetés
par la garde signature `NEO-GEO\0` à `$100` de P (7 caractères, deux moitiés,
deux ordres d'octets).

**Compression DSY3** : depuis deepeel 0.529.0, l'écrivain DSY3 emballe
nativement chaque bloc en un enregistrement kind 2 (LZ4 block, préfixé
`{u32 clen, u32 plen}` autour de `[kind interne][payload]`) — uniquement
quand strictement plus petit, jamais plus gros ; les lecteurs C et python
restent compatibles avec les fichiers anciens. `DEEPEEL_DSY_COMPRESS=0`
désactive. Gain mesuré sur la capture mslug 1200 trames : 3,6 Go → 647 Mo
sur la partition Windows NTFS (sur `/home` btrfs `compress=zstd`, les DSY
sont déjà compressés ~10× physiquement — supprimer des Go logiques ne
libère presque rien). Captures vivantes : `/run/media/m/Windows/deepeel-dsy/`.

**Artefacts** : `output/neogeo/ref-mslug/{ref.dsy (f1-1200), ours8.dsy et
ours-z.dsy (LZ4, 1200 trames) sur /run/media/m/Windows/deepeel-dsy/,
ours-ev2.dsy (événements f569-640, DSY1),
profile-mslug-569..580.bin, ref.mame-items.tsv}` ;
`/tmp/{cmp_dsy.py, ngpeek.c, syscheck.c, mslugcmp/*.png, dp-mslug-dsy*.log}` ;
trace d'instructions historique `/tmp/mslug-pctrace.log`.

### Décalage de trames et méthode

Sans profil, la comparaison brute du boot n’aligne pas : les phases BIOS
sont pilotées par l’IRQ et la cadence MAME (202 752 cycles/trame,
59,185 Hz) diffère légèrement des 60 Hz de m0boy, et une divergence
résiduelle du boot BIOS fausse ensuite tout alignement constant. Avec le
profil de hand-off chargé à la trame 569, le rejeu démarre sur l’état
référence et l’alignement attendu est l’offset 0.

La méthode reste : capturer la référence en DSY3
(`tools/neogeo_bizhawk.py --rom … --movie … --out ref.dsy`), capturer le
rejeu m0boy (`deepeel neogeo explore … --tas … --replay-only --dsy ours.dsy`,
`DEEPEEL_DSY_FRAMES` borne les trames, `DEEPEEL_DSY_SNAP` l’intervalle),
puis `deepeel desync ref.dsy ours.dsy --search N` pour l’alignement et
l’analyse par trame (`main_pc`, WRAM, image).

### Correspondance des blocs DSY3

| référence BizHawk | rejeu m0boy | contenu |
|---|---|---|
| `bz_maincpu` | `m68k_regs`, `main_pc` | état 68000 (registres, PC) |
| `bz_audiocpu` | `z80_regs` | état Z80 |
| `bz_upd4990a` | `rtc`, `rtc_serial` | RTC série uPD4990a |
| `bz_ports` | `input` | ports d’entrée |
| `bz_screen`, `image` | `image` | écran 320×224 BGRA |
| `bz_palette` | `palette`, `palette_live` | palettes |
| `bz_watchdog`, `bz_timing`, `bz_main_sr` | `clocks`, `board`, `board_ports` | horloges et board |
| `bz_ymsnd` | `ym2610`, `ym2610_regs`, `ym2610_adpcm` | son |
| `bz_spritegen` | `lspc`, `lspc_pending` | LSPC |
| `bz_soundlatch(2)`, `bz_systemlatch` | `bus_digest` | verrous bus |
| `wram`/`sram`/`zram`/`vram` | idem | mémoires |


## Journal du 2026-12-07 (suite) — rejeu TAS Top Hunter lancé

- **Profil** : `deepeel neogeo profile output/neogeo/hle-clean-reference/t0-source.dsy 569 /tmp/t0prof-569.bin`
  (la capture source contient les blocs timing/sr/pc à la trame 569).
- **Résolution TASVideos** : `dp_tasshot_emu` exige que le **répertoire
  parent** du film porte l'identifiant TASVideos (`NNNN[M|S]`). Le film est
  une publication : placé dans `/tmp/tas/6651M/`, il résout
  `emulator=BizHawk 2.9.1 kind=publication id=6651` (43666 trames). Un
  répertoire `9785S` (identifiant de soumission) ne résout pas.
- **Rejeu exécuté** :
  ```
  DEEPEEL_DSY_FRAMES=1200 build/deepeel neogeo explore output/neogeo/tophuntr.zip \
    --bios /home/m/Téléchargements/neogeo.zip \
    --tas /tmp/tas/6651M/mcbobx-tophuntr-1player.bk2 \
    --boot-profile /tmp/t0prof-569.bin --dsy /tmp/t0ours3.dsy --dsy-no-image
  ```
  Sortie : `replay 43666 frames, source BizHawk 2.9.1`, `HLE boot at movie
  frame 569`, code de sortie 0, DSY produit (967 801 octets, 1200 trames).
- **Comparaison** : `hle-clean-reference/t0-source.dsy` est une capture
  source (blocs `bz_*`), pas une référence aux domaines m0boy ; un
  `desync` direct compare des blocs différents. La comparaison trames
  documentées (`$10F275`, callbacks, images) demande une référence m0boy
  (type `ref-mslug/ref.dsy`) pour Top Hunter — prochaine action.

## Vérification du rejeu TAS Top Hunter (2026-12-07)

Le rejeu est désormais comparé aux captures source BizHawk sur les deux
fenêtres documentées, en mode rejeu pur (pas d'exploration de fourches) :

```sh
DEEPEEL_DSY_FROM=11990 DEEPEEL_DSY_FRAMES=12110 build/deepeel neogeo explore \
  output/neogeo/tophuntr.zip --bios /home/m/Téléchargements/neogeo.zip \
  --tas /tmp/tas/6651M/mcbobx-tophuntr-1player.bk2 \
  --boot-profile /tmp/t0prof-569.bin --dsy /tmp/t0ours12000.dsy \
  --dsy-no-image --replay-only --jobs 1 --max-total 0
build/deepeel desync /tmp/t0ours12000.dsy \
  output/neogeo/sync-12000-mmio/t0-source.dsy --domain wram
```

- **569–720** (`hle-clean-reference/t0-source.dsy`, décalage +9) :
  `wram`, `main_pc` et `palette` **identiques sur 152 trames**. Seules
  restent des différences transitoires d'une trame : `vram` à 617
  (28 octets à `+10c2a`, zone d'écriture sprite/tile), `zram`/`sram`
  1 octet à 570 (`$07FA`, `$D00021`), résorbées la trame suivante.
- **11990–12110** (`sync-12000-mmio/t0-source.dsy`, mêmes numéros) :
  `palette` identique ; `wram` identique sauf 1 octet transitoire à la
  première trame de la fenêtre (`$10F273`) ; `main_pc` ne diffère qu'à la
  trame 11998 par la phase de la boucle d'attente `$0CDC/$0CE0`
  (`tst.b $10008E` / `beq`), pas par un changement de chemin ; `vram`
  transitoire à 12044 (23 octets à `+10c2a`).

- **14992–15008** (`sync-15000-timed/t0-source.dsy`, mêmes numéros) :
  `palette` et `vram` identiques ; `wram` et `main_pc` ne diffèrent qu'à
  la première trame de la fenêtre (4 octets à `$10F268`, phase de boucle),
  puis sont identiques.

La divergence réelle autrefois observée vers la trame 12 068 (MULU.W) ne
se reproduit plus : l'état de jeu (`wram`) et la palette restent alignés
sur toute la fenêtre. Les écarts résiduels sont des octets transitoires de
RAM sonore/sauvegarde et des phases de boucle au bord de trame, pas des
divergences de logique de jeu. Toutes les fenêtres de référence BizHawk
disponibles (560–720, 11 990–12 110, 14 992–15 008) donnent le même
verdict. La capture m0boy de référence
(`hle-clean-reference/t0-m0boy.dsy`, boot 560, antérieure aux corrections)
reste historique et ne doit pas servir de base de comparaison.

## Film complet Top Hunter 6651M : verdict (2026-12-07)

La référence BizHawk est désormais capturable sur tout le film. Deux
prérequis ont été corrigés : le build `output/neogeo/bizhawk-2.9.1`
(assembly 2.9.1.0, domaine `m68000 : System Bus`) et les diffs DSY3 de
`tools/neogeo_bizhawk.py` (`write_frame` cherchait un bloc précédent avec
une clé `bytes` dans un dictionnaire à clés `str`, donc chaque trame
réécrivait tout). La capture peut se limiter aux domaines utiles :

```sh
DEEPEEL_DSY_SNAP=100000 DP_NG_CAPTURE_DOMAINS=wram,sram,palette,palette_live,main_pc,vram,zram \
DEEPEEL_BIZHAWK_291=output/neogeo/bizhawk-2.9.1 \
python3 tools/neogeo_bizhawk.py --rom output/neogeo/tophuntr.zip \
  --bios neogeo.zip --movie /tmp/tas/6651M/mcbobx-tophuntr-1player.bk2 \
  --first 560 --last 43666 --out output/neogeo/t0-ref-full.dsy
```

Rejeu correspondant (20 min) :

```sh
DEEPEEL_DSY_FROM=560 DEEPEEL_DSY_FRAMES=43666 build/deepeel neogeo explore \
  output/neogeo/tophuntr.zip --bios neogeo.zip \
  --tas /tmp/tas/6651M/mcbobx-tophuntr-1player.bk2 \
  --boot-profile /tmp/t0prof-569.bin --dsy output/neogeo/t0-ours-full.dsy \
  --dsy-no-image --replay-only --jobs 1 --max-total 0
```

Comparaison (`--offset-b 9` : notre rejeu démarre à la trame 569, la
référence à 560) sur **43 098 trames communes, 569 → 43 666** :

| domaine | verdict |
|---|---|
| `palette` | **identique** sur 43 098 trames |
| `wram` | identique après tolérance des transitoires ; en ignorant la page de pile `$10F200-$10F2FF`, seuls 29 trames diffèrent de 2 octets (`$B748`) et se résorbent en ≤ 2 trames |
| `main_pc` | identique après tolérance ≤ 2 trames (27 109 trames avec l'alternance de phase `$0CDC/$0CE0` de la boucle d'attente) |
| `vram` | identique après tolérance (2 379 trames, 66 octets au plus, écritures sprite/tile au bord de trame) |
| `sram` | identique après tolérance (31 120 trames, 3 octets `$D00020-21`) |
| `zram` | identique après tolérance (42 692 trames, 58 octets d'état du Z80/YM2610) |

**Aucune divergence soutenue** : toutes les différences résiduelles sont
des blips d'une à quelques trames aux bords de trame (phase de boucle,
pile/scratch, état sonore), et l'état de jeu revient identique. La
divergence historique vers 12 068 (MULU.W) n'apparaît plus.

## Différentiel HLE BIOS vs BIOS réel (2026-12-07)

Le HLE BIOS vit dans **m0boy** (`targets/neogeo/runtime/neogeo_bios_hle.c`) ;
le détail et le journal de travail sont dans `m0boy/docs/NEOGEO-HLE.fr.md`.
La référence de synchronisation vérifiée est `sp-s2.sp1` (CRC `9036d879`),
sélectionnée par `--bios-key euro` ; l'ancien tableau qui annonçait
`euro = sp-e` était faux.

Le mode de mesure exploitable sur une cartouche quelconque est
`neogeo_host CART BIOS --bios-key euro --bios-hle=euro --check-armed
--bios-check N` : les deux machines exécutent le **même BIOS réel depuis le
reset**, seule la machine HLE a les services armés. C'est le vrai diff
« avec / sans services HLE » ; un boot HLE depuis le reset n'existe encore que
pour Metal Slug et Top Hunter (blobs gelés par cartouche).

Script de campagne : `m0boy/tools/neogeo/neogeo_hle_sweep.sh`.

```sh
m0boy/tools/neogeo/neogeo_hle_sweep.sh \
  --roms "/run/media/m/Windows/data/neogeoaesmvscomplete/Neo Geo AES - MVS/Final Burn Neo romset" \
  --bios ~/Téléchargements/neogeo.zip --frames 400 --jobs 8 \
  --report /tmp/neogeo-hle-sweep.md
```

Résultat du 2026-12-08 sur les 170 cartouches FBNeo : **153 bit-identiques**,
7 divergences (flipshot, ganryu, mslug4, nitd, preisle2, rotd : registres
résiduels qui n'affectent ni PC/SP/WRAM utile/VRAM ; jockeygp : dérive
persistante du chemin `SYSTEM_IO`/crédit après la trame 294), 10 non bootables
(7 P ROM chiffrées, `powerins` qui n'est pas un jeu Neo Geo, `puzzldpr` split
sans C/M/V, `neogeo.zip` qui est le BIOS). Metal Slug et Top Hunter sont
bit-identiques sur 2 000 trames (services armés) et 2 000/2 000 sur leur profil
post-menu. `pbobblen` boote désormais (puce P `ep1` reconnue).

Corrections de cette campagne :

- les trames où un service atomique chevauche la frontière vidéo ne sont plus
  comptées comme divergences (compteur de trames sautées, écart de cycles
  borné). Pendant le boot BIOS, où les deux machines peuvent rester
  déphasées plusieurs dizaines de trames (jockeygp 108, s1945p 9), le saut
  n'a pas de plafond : la comparaison reprend au hand-off. Une dérive qui ne
  se résorbe pas avant la dernière trame reste une divergence ;
- contrat `a5 = $10F300` après une entrée BIOS directe qui fait
  `lea $10F300,a5` (corrige Metal Slug trame 766) ;
- les services non réimplémentés (calendrier RTC, crédit descendant, carte,
  how-to-play) laissent le **code BIOS réel** s'exécuter quand l'image réelle
  est présente, au lieu d'un `rts` muet (resynchronise douze cartouches qui
  lisaient le calendrier RTC à l'écran attract) ;
- `CONTROLLER_SETUP` (`$C004D4 -> $C18462`) est porté en C avec le contrat de
  registres (`a5/a4/a2/d0`) et le coût exact (158 cycles), validé par
  `NG_CHECK_CALL` : le HLE lit le DIP par le port hôte `$300001` et relâche
  `$380001`, les manettes restant servies par les ports mémoire de l'hôte.

## Horloge RTC du rejeu (2026-12-08)

Le modèle uPD4990A du runtime m0boy part d'une époque fixe
**2010-01-01T00:00:00 UTC** (Unix `1262304000`), la même que MAME/BizHawk. C'est une
entrée du rejeu, pas l'horloge de la machine hôte : sans cela deux exécutions
d'un même film ne liraient pas la même date.

Le chargeur de film (`src/core/dpmovie.c`) lit désormais
`SyncSettings.RTCSettings.InitialTime` du BK2 et l'applique, quelle que soit la
date (auparavant seul `2010-01-01T00:00:00` était accepté). `UseRealTime` doit
rester `false` ; sinon le film est refusé comme non déterministe. Priorité :

1. `--rtc VALEUR` explicite (`YYYY-MM-DD[THH:MM:SS]`, époque Unix, ou
   `system` pour l'horloge de l'hôte en jeu libre) ;
2. l'`InitialTime` du film TAS ;
3. 2010-01-01 UTC.

L'époque est posée après le profil de boot / bloc HLE (`dp_neogeo_set_rtc`),
donc elle n'est pas écrasée par le snapshot ; les appels `READ_CALENDAR`
ultérieurs la voient.

## Boot HLE sans image BIOS (2026-12-08)

Le profil de boot gelé n'est plus la voie de livraison. Dans m0boy,
`ng_bios_hle_boot()` **reconstruit en C** l'état du hand-off `jmp $122`
(registres 68000, SRAM, page de travail WRAM, motif VRAM, registres
LSPC/board, phase série uPD4990A, frontière trame 279 / cycle 56 756 140) à
partir des constantes du BIOS synthétique et de l'en-tête de la cartouche.
`neogeo_bios_boot.h` n'est plus lu ; `--check-blob` est supprimé.

Conséquence pour deepeel : `ng_cart_load(..., bios = NULL, ...)` charge une
cartouche sans BIOS, et `neogeo_host CART --bios-hle=euro` démarre sans
troisième argument. L'horloge de film et l'offset restent ceux du §« Horloge RTC
du rejeu » : offset de 280 trames (`machine F-280`), époque RTC posée après le
boot.

La référence de synchronisation reste le **vrai BIOS** exécuté par deepeel
(capture au hand-off, `deepeel desync events --summary`). Le contrôle
différentiel `--bios-check` compare le boot C au boot réel à partir du
hand-off ; les zones non fonctionnelles (ZRAM, VRAM précoce, minuteurs YM/RTC,
compteur d'instructions, pile morte) s'ignorent via `NG_CHECK_IGNORE` en plages
multiples. État au 2026-12-08 : **160/160 cartouches jouables** démarrent
300 trames sans faute sans BIOS, après six correctifs généraux (stub de
hand-off `$C11286`, signature cartouche sur 7 octets, vecteurs 68000 32 bits
`00 C0 xx xx`, copie soft-DIP exacte `rec[6..17] >> 4`, miroir
`$FEE8/$FEE9`, handler de menu `$C111EA`). Les 7 P chiffrées et les 3 entrées
sans programme (`neogeo`, `powerins`, `puzzldpr`) restent hors campagne. La
parité stricte avec le vrai BIOS reste en retrait sur le timing menu/relance
(`superspy`, `neocup98`, `jockeygp`) et sur le record carte mémoire `$FDD2`
(`irrmaze`, `quizkof`) : écarts suivis, sans faute.

Le détail des mesures, des classes d'échec et des suites est tenu dans
`m0boy/docs/NEOGEO-HLE.fr.md`, section « Journal du 2026-12-08 (suite) — boot
reconstruit en C, sans image BIOS ». Prochaine étape côté deepeel : brancher
`neogeo explore` sur ce boot C (sans image BIOS) et revalider le rejeu TAS avec
l'offset de 280 trames.

### Replays sans BIOS : table de zoom et requête de relance (2026-12-08)

La campagne « sans faute » ne garantissait pas l'image : `deepeel neogeo
explore --bios-hle` affichait un écran noir sur les replays. Deux correctifs
côté m0boy :

- `ng_cart_load(..., bios = NULL, ...)` **régénère** `$000-lo.lo` (table de
  zoom Y, 128 Kio) au lieu d'un octet nul. Sans elle `sprite_row` sortait tôt
  et aucune sprite/décor n'était dessiné ;
- `SYSTEM_RETURN` relance maintenant par la **requête 2** ($FD81=2), le chemin
  de sélection du menu : `$D00060` nul mène à `$C11260` et au vrai `d0=2`.
  La requête 0 renvoyait `$FDAE=0`, le stub d'auto-test du jeu rappelait
  indéfiniment `SYSTEM_RETURN` (palette/VRAM jamais écrites).

`mslug` sans BIOS dessine désormais (900 trames, 55 couleurs ; TAS 162
couleurs). Les sets à P2 protégé (`mslugx`, `kof98`…) restent noirs : leur
test de banque `$2FFFFF` attend le P2 déchiffré (NEO-PCM2), chantier distinct.

### Rejeu TAS sans BIOS : le menu ne doit pas être sauté (2026-12-08)

`deepeel neogeo explore mslug.zip --bios-hle=euro --tas <film>` restait sur
« INSERT COIN » alors que la référence avec BIOS jouait. La cause est le menu :
le HLE relançait la cartouche au hand-off (trame 280) et brûlait les pièces
(trames 564/567) et le start 2 joueurs (578) du film en attract. Avec `--tas`,
le boot C gare désormais la machine sur l'écran titre et laisse le film choisir
le jeu (`ng_bios_hle_wait_start`) ; les pièces sont comptées sur
`$D0003A/$D0003B` (et non le compteur de son `$D00038/$D00039`) et la relance
publie l'état mesuré de la référence en trame 580 (`$FD80=$82`, `$FD81=$03`,
`$FDAE=$03`, `$FDAF=$02`, record `$FDB0..$FDB7`, compteurs de pièces remis à
zéro). Le BIOS échantillonne les manettes au VBlank : le runtime mémorise cet
échantillon pour ne pas perdre un appui d'une trame.

Mesure : `mslug` pur HLE affiche **HOW TO PLAY** en trame 600 comme la
référence (137 couleurs), la trame 720 est identique, et les drapeaux de
lancement concordent. Le vrai BIOS passe au jeu vers la trame 736 (HUD 2
joueurs) ; le HLE reste sur les pages HOW TO PLAY. L'écart est documenté dans
`m0boy/docs/NEOGEO-HLE.fr.md` (reprise asynchrone du handler `$128` de la
cartouche par le chemin de crédit `$C11728`/`$C11752`), pas encore reproduite.
Le reste du rejeu et la couverture ne sont pas affectés ; suite 225/225 verte.

### Crédit `$128` et continuation `$C11752` (2026-12-08, suite)

Le runtime HLE câble maintenant la reprise asynchrone du handler de crédit
`$128` depuis `SYSTEM_IO` : au retour, `$C11752` applique `$10FD81=3`,
`$FEE1=1`, `$FDDA=0`, `$FEE0=0` et rend la main à la cartouche avec la pile du
`SYSTEM_IO` appelant (plus de saut sauvage sur `$000004`). Le test de crédit
`$C116D8` a aussi été corrigé (extraction des bits 6,4,2,0 de `$10FDAD` par
`add.b`/`addx.b`). Ces deux points sont nécessaires mais pas suffisants :
la référence écrit `$FD81=3` depuis le menu BIOS (`$C11774`), et la branche
`SYSTEM_IO` équivalente reste court-circuitée par `$FDDA`/la branche
« crédit appliqué » (`$FD81=6`). Le rejeu `--tas` conserve donc la relance
directe au start ; `mslug` reste synchronisé sur HOW TO PLAY aux trames
600/720, la bascule vers le jeu (~736) reste l'écart ouvert. Suite 225/225.

### `$C1173A` et latence du hand-off (2026-12-08)

Le traceur réel a établi que le chemin de crédit écrit `$10FDB4` avec la valeur
rotée de `$10FDAD` en `$C1173A` (bits 6,4,2,0), puis `$C11742`/`$C1174E`/
`$C11752`/`$C1176E` jusqu'à `$10FD81=3`. Le HLE stockait à tort le mode de
crédit, d'où `FDB4=0` et la sortie du chemin : corrigé.

Reste un écart de latence mesuré : la séquence du menu cartouche prend ~19
trames HLE contre ~6 réelles, et le hand-off synthétique `$C11286` démarre la
cartouche ~13 trames trop tard ; `$10FD80=82` arrive donc après l'appui start
de 578 au lieu d'avant. La relance directe au start reste le comportement
livré ; `mslug` reste synchronisé sur HOW TO PLAY aux trames 600/720. Suite
225/225.

### Menu cartouche rendu à la première pièce (2026-12-08)

Le HLE attendait l'appui start pour rendre la main à la cartouche ; la
référence la rend à la première pièce. Un hook de trame crédite désormais les
pièces à chaque frontière (`ng_bios_hle_frame`) et le crédit est remonté à la
boucle garée (`credit_fresh`), qui entre dans le dispatch `$122` avec
`$FD80=82/$FD81=02/$FDAE=03/$FDAF=01` et remet le type de record manette à 0.

Comparaison pixel à pixel avec le vrai BIOS sur `mslug` (`--tas`) :

```
600 diff 0    720 diff 0    733 diff 0    736 diff 178588
```

et l'état de lancement en trame 580 concorde exactement
(`FD80=82 FD81=03 FDAE=03 FDAF=02 D00034=0000`). La bascule HOW TO PLAY →
jeu (733→736) reste l'écart ouvert ; la zone BIOS `$10FC00..$10FCFF` est
peuplée en référence et nulle dans le HLE. Suite 225/225.

### Piste `$10FC00` (2026-12-08)

Le watch d'écritures montre que `$10FC00..$10FCFF` est de la comptabilité
BIOS réécrite chaque trame (son/RTC), pas un bloc du hand-off ; une seule
écriture en trame 733. Ce n'est pas le déclencheur de la bascule 733→736.
Prochain axe : l'état caché qui diverge en trame 734 alors que 566→733 est
déjà identique à la référence.

### Hook de sortie BIOS et état exact (2026-12-08)

`DP_NG_BIOS_EXIT=STEM` arme un observateur de pas : à chaque entrée du
compteur programme à `$122` (le saut BIOS → cartouche), il imprime la trame,
le cycle 12 MHz, le compteur d'instructions, PC/SR/USP, D0-D7, A0-A7, la banque
P, `sys` et `frame_phase`, et écrit l'état complet au format NGB3
(`STEM-f<TRAME>.ngb3`) plus les 64 Kio WRAM/SRAM bruts pour un diff direct.
Même point des deux côtés : le HLE pose aussi PC=$122.

Rejeu `mslug`/TAS, BIOS réel contre HLE pur :

| sortie | réel | HLE |
|---|---|---|
| automatique trame 279 | cycle 56756140, SR 2704, 39 octets de pile BIOS différents | cycle 56756140, SR 2700, même état ailleurs |
| après pièce | **trame 566**, cycle 114945870, D0=3, D1=$0000FF82, SR **$2704**, A0=$00C111EA, A1=$00D0011A, A2=$0010007E | **trame 565**, cycle 114554888, D0=3, D1=$00000002, SR **$2004**, A0=$0010E48C, A1=$0010007A, A2=$00D00124 |

Au relancement, 187 octets de WRAM (pile `$10F2A0-$10F2FF`) et 127 octets de
SRAM (`$D0001C`, `$D00020-22`, `$D00038`, `$D0005D`, `$D0010B…`) diffèrent. Le
SR réel a le masque d'interruption à 7 (`$0700`), le HLE à 0 : le jeu reçoit
donc ses VBlank à un autre moment. La capture DSY BizHawk/MAME des trames
560-582 (`tools/neogeo_bizhawk.py`, domaine `main_pc`) place la première
instruction cartouche en **trame 569** (`pc=$05A868`) : le BIOS réel de
deepeel (566) est déjà trois trames en avance sur la référence, le HLE (565)
quatre. L'écart n'est donc pas seulement HLE.

### Configuration BIOS : API TASVideos (2026-12-08)

L'API TASVideos ne transporte pas les réglages de synchronisation de
l'émulateur. Le choix BIOS/DIP est dans le `SyncSettings.json` du BK2, sous
`DriverSettings` / `"[<driver>] bios"` ; `dpmovie.c` le lit et retombe sur
`"euro"` quand la clé est absente (c'est le cas de `mamuuuut-metalslug.bk2`,
qui ne pin que l'horloge 2010-01-01 et un DSW `[kizuna]`). Le défaut MAME est
donc `euro`, soit `sp-s2.sp1` (CRC32 `9036d879`), pas `us-v2` comme l'écrit
encore la doc HLE de m0boy. `deepeel --bios` charge bien ce même BIOS.

`DP_NG_BIOSLOG=1` (avec ou sans `DP_NG_ENTRYLOG`) journalise aussi les trames
exécutées en BIOS : sans lui, `NGENTRY` ne montre que le code cartouche
(`pc < $100000`), ce qui masque toute la phase menu.

### Horodatage de la relance par pièce (2026-12-08)

Rejeu `mslug`/TAS, BIOS réel deepeel contre BizHawk 2.9.1/MAME :

- deepeel crédite la pièce 1 à la trame 564.93 et saute à `$122` à la trame
  **566.93**, avec **un seul crédit** en SRAM ($D00034=1) ; la pièce 2 (ligne
  567 du film) est traitée par la **cartouche** à 567.92, après la main ;
- BizHawk crédite la pièce 1 ($D00034=1) puis la 2 ($D00034=2) et n'entre dans
  la cartouche qu'aux trames 568/569 ; le BIOS y **efface les crédits** à la
  main ($D00034=0 à partir de 569).

Attention à l'endianness des captures MAME : l'item `bz_maincpu` de la DSY est
la RAM 16 bits du 68000 en mots little-endian, donc **échangée par paires**
d'octets par rapport aux tableaux `wram`/`sram` de deepeel. Après échange,
l'enregistrement de main du BIOS concorde presque octet pour octet (seuls
`$10FD80` et `$10FD8B` diffèrent à l'instant du saut).

Avec un report de main de 4 trames (`NG_HLE_HANDOFF_DELAY=4`, expérience locale),
le HLE sort à la trame **569** avec deux crédits (même instant que MAME), mais
la trame 600 montre encore `HOW TO PLAY` / `CREDIT 00` : chez MAME aussi le
crédit est à 0 dès la main, donc l'affichage n'est pas le discriminant. Le
prochain contrôle porte sur l'état cartouche aux trames 720-740 (via
`bz_maincpu` ré-échangé, l'image DSY étant noire par intermittence).

### Frontière de trame au VBlank : la vraie cause (2026-12-08)

Le menu test du BIOS ne sélectionnait pas le soft-DIP : le curseur du menu
haut niveau restait sur `HARDWARE TEST` (ligne 0) et ouvrait HARD DIP au lieu
de `SETTING UP THE CABINET`, laissant `$D00226` à `0103` (défauts LEVEL-4 /
HOW TO PLAY) et le jeu sur son écran d'attente.

Deux pistes ont été écartées, mesures à l'appui :

- **Décaler les masques du film** (`masks[f]` = ligne `f - 1`) alignait bien
  les valeurs de port lues par le BIOS, mais décalait aussi l'entrée du menu
  test : un `Down` restait perdu pendant l'initialisation du menu. Le parser
  applique donc de nouveau **la ligne `f` à la trame `f`**, sans décalage.
- `DP_TAS_PAD_SHIFT` n'agit pas sur l'application des entrées en `--replay-only`
  (seulement sur le reporting `k`) : ce n'était pas la piste.

La cause réelle était la **frontière de trame du runtime Neo Geo**. `s->frame`
et l'émission `NG_FRAME` se faisaient au début du balayage visible
(`phase == frame_phase`, phase 0). BizHawk/MAME capturent « fin de trame `N` »
au **VBlank**, et le BIOS échantillonne les manettes à ce même VBlank. Le
runtime avançait donc sa trame et appliquait l'entrée du film une fraction de
trame trop tôt : l'initialisation du menu test se terminait juste après le
premier `Down` du film, qui était ignoré.

Correctif (`targets/neogeo/runtime/neogeo.c`, m0boy) : le compteur de trame,
`NG_FRAME`, `picture_ready` et le tick HLE se font désormais dans la branche
`VBLANK_IRQ`, au même instant que l'échantillonnage des pads. La numérotation
deepeel coincide alors avec celle de BizHawk (fin de trame au VBlank).

Vérification, film `mamuuuut-metalslug.bk2`, BIOS `euro` (`sp-s2.sp1`) :

| mesure | avant | après |
|---|---|---|
| entrée du menu test | trame 288 (fin de trame) | trame 288, même PC que BizHawk |
| `Down` (ligne 289) vu par le menu | non | oui, trame 290 |
| `Down` (ligne 291) / `A` (ligne 292) | un seul `Down` puis `A` | les deux `Down` puis `A` |
| commit soft-DIP `$D00226` | jamais | `0103 → 0107`, trame 314 |
| image trame 285-335 | curseur une ligne trop haut | **identique pixel par pixel** à `mslug-menu.dsy` |
| image trame 590-620 | écran HOW TO PLAY | **identique** à `mslug-img.dsy` (jeu Metal Slug) |

Résidu observé : quelques trames (591, puis 597/602/607/612/617) diffèrent de
960 pixels (une ligne du HUD) ou ~6 000 pixels pour 591, périodiquement toutes
5 trames. La section suivante montre que ce n'est pas le compteur d'animation
(il a été corrigé et le résidu subsiste) mais un décalage de registre de
balayage en cours de trame. Ces nombres sont des observations de l'outil, pas
des mesures matérielles.

### Phase du compteur d'animation LSPC (2026-12-08)

Une fois les trames alignées, il restait des écarts d'image alors que la VRAM
et la palette étaient identiques à 6 octets près : trames 622/627/632
(960 à 2 880 pixels), puis, à partir de la trame 1738 et surtout de 2030 à
4500, des milliers de pixels sur les sprites animés. Le compteur
d'auto-animation de la capture MAME (`bz_spritegen[0]`, avec son compteur de
rechargement en `[2]`) et le nôtre (`lspc[8]`/`[9]`) ne différaient que de un
cran, et seulement aux trames d'incrément : notre tick se faisait à
`phase == VSYNC` (ligne 256), donc après l'image ; MAME programme son timer à
VSSTART, le compteur est déjà avancé quand la trame suivante est dessinée.

Correctif dans `targets/neogeo/runtime/neogeo.c` (m0boy) : le tick du compteur
d'animation se fait au début du balayage visible (ligne 16), avant
`video_boundary`, au lieu de la ligne 256. L'image dessinée et l'état capturé
utilisent alors le même cran que MAME.

Mesures après correctif, film `mamuuuut-metalslug.bk2` :

| mesure | avant | après |
|---|---|---|
| `lspc[8]`/`[9]` contre `bz_spritegen[0]`/`[2]` | un cran de retard aux incréments | **identiques** (trames 620-629) |
| menu test, trames 285-335 | identiques | **identiques** |
| trames 618-650 | 622/627/632 différentes (960/2 880/960 px) | **toutes identiques** |
| trames 2080-2120 | 1 619 à 1 899 px | **64 px** constants |

Reste ouvert au terme de cette passe : le petit écart de 64 pixels (un élément
de score/HUD) ; les bandes d'une ligne des trames 591/597/602/607/612/617 ; et
surtout le désync de logique de jeu à la trame 4557, indépendant de
l'animation : la WRAM du jeu diverge (`$10120A`, `$103FA0`…) alors que le BIOS
lit les mêmes entrées (`$10FD96-$10FD9D` identiques jusqu'à la trame 4561).

Ces trois résidus partagent une même variable BIOS, `$106F28`, compteur de
phase des clignotements (le bit 0 choisit la direction d'un effet créé par le
BIOS). Il vaut `$0B` chez MAME et `$0C` chez nous à la trame 620, et reste
décalé de un ensuite : il est incrémenté aux mêmes trames, mais une fois de
trop au démarrage du jeu (première incrémentation un cran plus tôt). D'où la
parité inversée des trames 591/597/…, l'écart de 64 px de 2080 à 2120, et
l'objet clignotant créé en plus à la trame 4557 (`$101208`/`$10120A`), sans
changement des variables de jeu ni des entrées. C'est donc un écart
d'ordonnancement à la transition d'écran, pas un défaut du rendu ni du noyau.

`tools/neogeo_bizhawk_mame.lua` capture aussi, sous `trace`, le bloc SRAM
`$D00000-$D0FFFF`, la shadow WRAM `$10FD80-$10FDA1` (soft-DIP) et les lectures
de `$10FD96-$10FD97` (entrées du BIOS), utiles aux diffs.

### Fidélité matérielle du 68000 : le multiplicateur (2026-12-09)

Audit des coûts de cycle que la synchronisation avait réglés sur la référence.
Source matérielle : *M68000 8-/16-/32-Bit Microprocessors User's Manual*,
section 8. MULU fait `38+2n` cycles, MULS `38+2n` aussi, avec `n` = nombre de
bits à 1 de la source (MULU) ou de transitions 01/10 de la source concaténée
avec un 0 (MULS) ; le maximum documenté est 70. Le tableau 68000 de MAME
(`m68k_in.lst`, colonne 0) donne au contraire **54 fixes** pour les deux, une
valeur moyenne de son cœur Musashi. BizHawk 2.9.1 utilise ce cœur pour le Neo
Geo : 54 est donc ce que voit le film, pas ce que fait la puce.

Le runtime Neo Geo activait `MD_FIXED_MULTIPLY_TIMING` pour **toutes** ses
exécutions : l'exploration ordinaire, pas seulement le rejeu TAS, tournait donc
sur l'approximation de l'émulateur. C'est corrigé : le multiplicateur du 68000
suit désormais `38+2n` par défaut ; un champ `mul_fixed` du CPU et
`NG_MAME_ALU_TIMING=1` rétablissent les 54 clocks de MAME. Le profil
`profiles/compat/bizhawk-neogeo.compat` l'active pour les films BizHawk/MAME,
et `deepeel neogeo explore --tas` l'applique avant de créer la machine.

Les autres coûts vérifiés concordent déjà avec le manuel : opérations de bit
sur registre de données (6/8/10/8 cycles, +4 en immédiat), calcul d'adresse
effective (table 8-1), et DIVU/DIVS restent sur le modèle microcode variable
(122-158 / 140-158) du runtime.

Mesure de non-régression, film `mamuuuut-metalslug.bk2`, rejeu `--tas`
(profil appliqué) : trames 1 à 360 capturées, **51/51 trames de 285 à 335
identiques pixel par pixel** à `mslug-menu.dsy`. L'exploration sans film garde
le temps matériel. Écart connu et assumé : MAME fixe aussi DIVU/DIVS à 140/158 ;
les films rejoués n'en dépendent pas, le profil ne les touche donc pas tant
qu'un rejeu complet ne l'a pas validé. Observations de l'outil, pas des
mesures de matériel.

### Film complet : horloge RTC du BIOS et phase de `$106F28` (2026-12-09)

Le rejeu depuis le reset restait décalé à la transition d'écran du démarrage :
le BIOS quittait sa boucle de palette environ 30 trames trop tôt, le premier
crédit du film (ligne 564) était alors accepté par notre BIOS mais ignoré par
MAME, et le cartouche démarrait deux trames trop tôt. Le compteur BIOS
`$106F28`, incrémenté toutes les deux trames par le jeu, restait donc en avance
d'un cran : c'est lui qui créait un objet clignotant de plus à la trame 4557
(`btst.b #0,$106F28` à `$52C3E`), puis faisait diverger l'image jusqu'à la fin.

La cause est la broche TP du uPD4990A. Après la commande 7 (TP 4096 Hz), MAME
laisse le BIOS observer une impulsion à 1 Hz, sans front au moment de l'écriture ;
notre modèle réarmait la TP à 4096 Hz et basculait immédiatement, ce qui
terminait la boucle d'attente du BIOS. Le profil de compatibilité active
désormais `NG_MAME_RTC_TP=1`, qui reproduit cette observation (`rtc_half_period`
= 1 Hz, pas de bascule à l'écriture) ; le runtime garde par défaut le
comportement de la puce (4096 Hz, bascule immédiate). Le même profil porte
maintenant les temps MAME de DIVU/DIVS (140/158 clocks fixes, table
`m68k_in.lst`), en plus des 54 clocks fixes de MULU/MULS déjà présents.

Mesures sur `mamuuuut-metalslug.bk2`, profil appliqué (`NG_MAME_ALU_TIMING=1`,
`NG_MAME_RTC_TP=1`) :

| mesure | résultat |
|---|---|
| menu test, trames 285-335 | **51/51 identiques** pixel par pixel à `mslug-menu.dsy` |
| cartouche, première instruction | trame **569**, `pc=$05A868`, comme BizHawk/MAME |
| `$106F28` à la trame 575 et après | **identique** à la référence |
| fenêtre dense 4400-4700 | **toutes les images identiques sauf la trame 4468** (48 px transitoires) |
| trame 4557, variables de jeu `$10120A` / `$103FA0` | **identiques** (`$3F` / `$00`) |
| trame 4557, `$106F28` | **identique** (`$01`) |
| trame 4557, WRAM | 10 octets, tous dans la page de travail BIOS `$10F261-$10F29D` |

L'écart de 4557 n'est donc plus une divergence de logique de jeu : seuls des
octets de pile/scratch du BIOS diffèrent par intermittence. Ces nombres sont
des observations de l'outil (machine concrète, RAM à zéro), pas des mesures de
matériel.

## Débit de rejeu et de capture (2026-12-09)

Constat : Metal Slug 5776M tournait à ~9 fps en `desync run --watch` ; m0boy seul ~33 fps.
Mesures de l'outil (RAM à zéro, pas du matériel), 1500 trames `--replay-only --dsy`, domaines
`wram sram zram vram palette_live image main_pc` identiques avant/après chaque changement :

- **Référence BizHawk** : les dumps WRAM/SRAM/palette passaient par des tables d'octets Lua
  (85 ms/trame). Ils viennent maintenant de la capture MAME native (`read_range` sur le bus,
  `tools/neogeo_bizhawk_mame.lua`) : 0,04 ms. Reste `frameadvance` (~22 ms, cœur MAME du hook,
  BIOS réel) et la capture d'écran PNG (~5 ms). `DP_NG_PROFILE=1` écrit le temps par phase.
- **m0boy** : `getenv` dans le chemin chaud (par évènement bus et par pas CPU) mis en cache ;
  `bus_digest` (domaine légitime, absent de la référence, hors empreinte d'état) calculé sans
  passer par une ligne d'octets (plus de blocage de store-forwarding) et avec une seule
  multiplication chaînée par évènement. Les valeurs de `bus_digest` changent : ne pas comparer
  avec des `.dsy` antérieurs. 45 s → 24 s (~62 fps, 2,2 s de démarrage compris).
- `--play` (`tools/neogeo_bizhawk.py`) : rejoue le film dans EmuHawk visible.
- `desync run` : l'identifiant TASVideos s'arrête au champ suivant (`zip=`).

Limite : 500-1000 fps n'est pas atteint. Le profil restant est plat (rendu `scan_row` 7 %,
observateurs ROM `run_path`/`obs_rom` 13 %, `event` 23 %, lecture bus 7 %) ; piste suivante :
supprimer les observateurs d'exploration et les `atomic` par opcode en rejeu seul, et ne
rendre l'image que sur les trames capturées.

### Chemin direct par défaut (2026-12-09)

Un rejeu simple (`--replay-only`, sans reprise d'état) passe désormais par `core_dsy_movie` (boucle directe) pour toute
plateforme qui a `advance_frame` (Neo Geo, SNES, Saturn ; seule Neo Geo est mesurée). Le service par trame (flux d'écran,
watch, synchro référence, flight recorder) est un seul corps, `core_frame_services`, partagé avec l'explorateur.
Neo Geo, 1500 trames : 9,2 s contre 23,9 s (observation de l'outil) ; émulateur seul `neogeo_host` : ~260-300 fps.
Domaines identiques sauf `image` : l'explorateur retombait sur `ng_render` (fin de trame) aux trames 161, 277, 280, 287
car ses `m->load` effacent le compteur de lignes de capture ; la capture ligne à ligne du chemin direct est la bonne.
`desync run --watch` écrit maintenant son verdict (`dp_watch_verdict` : une ligne par `FLIGHT-DUMP`, puis le résumé).
`DEEPEEL_DSY_DIRECT=0` rétablit l'ancienne boucle.

Coût de capture (2026-12-09, suite) : le flight recorder ne tourne sur le chemin direct que si quelqu'un le lit (référence, watch,
dossier de vol) ; son ring mémoire est en DSY3 (trame complète toutes les 8, diffs entre) et la sauvegarde machine complète est
périodique (toutes les 8 trames, `state_hash` du timeline seulement à ces trames). Les DSY s'écrivent dans un thread (`dp_dsy_async_start`,
file bornée à 128 Mio, commun à toutes les plateformes), `DEEPEEL_DSY_DOMAINS` filtre les blocs, et le scanout ligne à ligne de
Neo Geo ne tourne que si le domaine `image` est capturé (`--dsy-no-image`). Neo Geo, 1500 trames, observations de l'outil :
8,3 s (synchrone) → 7,7 s (thread) → 6,1 s (sans image), domaines identiques à l'octet près.

## Service Mode du BIOS (sp-s2) : repérage

Désassemblage fait avec Capstone sur l'image BIOS remise en ordre 68000 (le fichier `sp-s2.sp1` est en mots
inversés ; adresses ci-dessous telles que vues par le CPU, `$C00000` + offset). Observations de l'outil sur
le BIOS, pas des mesures de matériel.

- **Détection** : la routine d'entrées `SYSTEM_IO` lit `$300081` à `$C1273E` (bit 7 = TEST, actif bas), en
  calcule le front dans `$BDE/$BDF(a5)` et, si le drapeau `$A81(a5)` est posé, saute à **`$C18F74`**
  (`$C12762`). Les autres lectures de `$300081` (`$C11EA6`, `$C173A6`, `$C174BC`) sont la configuration
  carte/pays (bits 6-7) et la lecture du commutateur au démarrage.
- **Entrée `$C18F74`** : `a5 = $10F300`, SR `$2700`, efface WRAM `$100000-$10FFFF` et VRAM, met en place le
  fond de menu, construit une liste de 7 entrées (curseur `$9D8(a5)`, bornes `0..6`) puis boucle sur les
  boutons (`$A97(a5)` bit 4 = sortie vers `$C1927E`).
- **Sélection** : `$C1927E` empile `$C19072` (retour au menu) et saute par la table de `$C19290` (une
  entrée longue par ligne du menu, index `$9D8(a5)` * 4). Chaque ligne est un écran : réglages soft DIP de
  la cartouche (les tables viennent de l'en-tête du programme du jeu, pas du BIOS), contrôle des entrées,
  etc.
- **Conséquence pour la couverture** : les replays qui passaient par ce menu lisaient des octets de la ROM de
  jeu (tables soft DIP, noms d'options) via du code BIOS ; ces lectures sont des données de la cartouche.

Reste à faire : désassembler les 7 écrans (table `$C19290`), identifier les lectures de l'en-tête
(`$114/$116/$11C`, 16 références `abs.w` au BIOS), porter le menu dans `neogeo_bios_hle.c` sans état gelé,
puis l'utiliser dans les replays de couverture.

## HLE par défaut : le TAS Metal Slug complet (2026-12-10, 0.551.0)

Sans `--bios`, `deepeel neogeo explore` (et `neogeo_host` de m0boy) démarre sur
le BIOS HLE ; la variante suit `--bios-key`, puis le BIOS nommé par le film, puis
`euro`. `--bios FICHIER` reprend le vrai BIOS.

Observation de l'outil sur le film 5776M (35 389 trames), comparé à la capture
BizHawk 2.9.1 en 59 points : au plus 23 octets de WRAM différents (4 à la fin :
résidus d'adresses du code BIOS), jusqu'à la dernière trame.

Ce qu'il a fallu reproduire, chaque écart ayant été localisé par `desync` puis par
la comparaison des cycles d'entrée/sortie du BIOS entre HLE et vrai BIOS :

- sauvegarde des soft-DIP et du bloc de sauvegarde de la cartouche au premier
  retour du jeu ;
- Service Mode réduit à ses effets sur la machine (le film règle les options) ;
- durée de l'animation du BIOS (243 trames) et relancement au même cycle que le
  vrai BIOS : le travail d'une trame du jeu peut finir à quelques cycles d'un
  VBlank, et quelques dizaines de cycles d'écart ajoutent une trame de retard
  (observé à la trame 7453) ;
- phase des compteurs de temps du BIOS (`$10FE88`, `$10FEE1/2`, `$D0004C`,
  `$D0005C/5D`, `$D00038`) : leurs retenues changent le coût de `SYSTEM_IO`
  (rupture observée à la trame 23855).

Limite : les durées et phases ci-dessus sont mesurées sur Metal Slug avec le BIOS
`euro`. D'autres cartouches démarrent, mais leur rejeu au cycle près n'est pas
vérifié.

## Compatibilité du HLE sur un romset complet (2026-12-10, 0.551.1)

Méthode : chaque cartouche tourne 900 et 1800 trames sous HLE puis sous le vrai
BIOS `euro`, et les images sont comparées (observation de l'outil).

- 152 cartouches affichent une image sous HLE ; aucune ne marche avec le vrai
  BIOS et échoue avec le HLE.
- Redémarrage à chaud : plusieurs jeux (Metal Slug 2, Art of Fighting 3, Samurai
  Shodown IV, Pulstar…) terminent leur initialisation par une temporisation qui
  laisse le watchdog redémarrer la machine. Le HLE relance alors la cartouche en
  requête 2, SRAM conservée, comme le vrai BIOS.
- Chargeur (m0boy) : l'ordre des banques P n'est plus inversé (KOF '96/'97), les
  puces `ep` ne sont plus écartées (Samurai Shodown III).
- Hors HLE, non émulé : P chiffrée (garou, kof99/2000/2003, mslug3/5, svc),
  protections ou graphismes chiffrés (mslugx, kof98, kof2001/2002, samsho5),
  archives incomplètes ou hors Neo Geo (puzzldpr, powerins, sbp).

## Fenêtre 5400-6000 du film Metal Slug (2026-12-12)

Rejeu courant (`deepeel neogeo explore mslug.zip --tas … --replay-only
--dsy … --max-total 0`), BIOS réel à côté de la ROM et profil de compatibilité
BizHawk appliqué (2 réglages), contre une capture BizHawk 2.9.1 de la fenêtre
(domaines image, wram, palette, main_pc).

**Aucune divergence soutenue** : 19 trames diffèrent isolément de 1 à 30 pixels
(5426, 5462, 5464, 5468, 5484, 5670, 5701, 5738, 5741, 5750, 5760, 5773, 5780,
5808, 5814, 5820, 5850, 5865, 5987), jamais deux de suite. Ce sont des phases de
registre de balayage, pas une divergence matérielle : elles ne sont pas
poursuivies au pixel près. Le grand écart observé après 5744 avec le binaire du
9 décembre (changement d'écran complet) n'apparaît plus avec le build courant.

Classement des correctifs : fidélité matérielle dans **m0boy** (MULU/MULS et
DIVU/DIVS variables par défaut, registre-hold du uPD4990A qui ne réarme pas la
TP) ; les approximations de l'émulateur d'enregistrement restent dans
`profiles/compat/bizhawk-neogeo.compat` (`NG_MAME_ALU_TIMING=1`,
`NG_MAME_RTC_TP=1`). Le rejeu complet 35 389 trames tourne avec ce profil.

Rejeu complet du 2026-12-12 avec ce même build : **35 389 / 35 389 trames**
capturées (première 1, dernière 35389), sans arrêt ni saut de trame.

## Reprise du diagnostic HLE — Top Hunter (2026-12-13)

Arrêt demandé après le diagnostic. Aucun changement de code dans deepeel ou
m0boy pendant cette passe. Les écarts ci-dessous sont des observations de
deepeel avec deux BIOS dans le même runtime m0boy. La référence de cette
comparaison est le BIOS réel US v2, sans profil de démarrage. Il faudra encore
comparer à BizHawk. Le profil NGB2 à la trame 560 contourne précisément la
phase à corriger.

### Reproduire

Depuis memscan, la base TASVideos locale a résolu le film de 43 666 trames
en BizHawk 2.9.1 (6651M / 9785S). Le rejeu a appliqué les deux réglages de
`profiles/compat/bizhawk-neogeo.compat` et l’époque RTC 1262304000. Les
archives et captures restent hors versionnement.

```sh
cart=output/neogeo/tophuntr.zip
film=output/neogeo/9785S/mcbobx-tophuntr-1player.bk2
build/deepeel tasdb emu "$cart" 43666
build/deepeel neogeo explore "$cart" --tas "$film" --replay-only \
  --bios "$HOME/Téléchargements/neogeo.zip" --bios-key us-v2 \
  --dsy /tmp/ng-real.dsy --dsy-no-image --max-total 0
build/deepeel neogeo explore "$cart" --tas "$film" --replay-only \
  --bios-hle us-v2 --dsy /tmp/ng-hle.dsy --dsy-no-image --max-total 0
```

Pour la fenêtre initiale, les deux captures ont été interrompues après
24 secondes. Les fichiers temporaires `/tmp/ng-{real,hle}.dsy` sont partiels.
Leur en-tête commence par `DSY3 00` et leurs premières trames diffèrent.
Comparer par numéro de trame. Le lecteur de `tools/neogeo_boot_profile.py`
exige `DSY3 01` pour fabriquer un profil. Pour le diagnostic seul, une copie
temporaire du lecteur acceptant le marqueur 00 a permis de lire les blocs
complets (`python /tmp/ngcheck.py real hle` si les fichiers existent encore).
Conserver la validation du convertisseur de profils. Pour une capture complète,
laisser les commandes finir. Retirer `--dsy-no-image` pour comparer les images.

### Premier blocage localisé

Le film entre en mode service, modifie les soft-DIP, insère une pièce dans
le monnayeur 2 à la trame 556 puis appuie sur Start 2 à la trame 570.
Les réglages en WRAM de $10FD84 à $10FD93 concordent à 560. Le crédit P2 est
présent des deux côtés. Valeurs hexadécimales, sauf les numéros de trame.

| Trame | BIOS | $10FD80–81 | $10FDAE–AF | $10FEE1 | $D00034–35 | $10FDB4 |
|---|---|---|---|---|---|---|
| 560 | réel | 02 02 | 02 01 | 09 | 00 01 | 00 |
| 560 | HLE | 02 02 | 03 01 | 0A | 00 01 | 00 |
| 569 | réel | 82 02 | 02 01 | 00 | 00 01 | 00 |
| 569 | HLE | 82 02 | 03 01 | 01 | 00 01 | 00 |
| 570 | réel | 82 03 | 02 02 | 01 | 00 00 | 02 |
| 570 | HLE | 82 02 | 03 01 | 00 | 00 01 | 00 |

À 570, les deux machines voient bien $10FDAC–AD = 04 04. Le HLE perd
l’appui pendant la dernière trame d’inhibition. À 720 il est encore en
requête 2 avec le crédit intact. Le BIOS réel est en requête 3. La trace
`NG_HLE_TRACE=1` situe le passage HLE à $C11286 à la trame 558.
Le diagnostic ne démontre pas encore que corriger le délai suffit.

### Plan de reprise, dans l’ordre

1. Dans `../m0boy/targets/neogeo/runtime/neogeo_bios_hle.c`, comparer
   `hle_menu_launch` au chemin US v2 $C11260–$C112CE. Le BIOS charge 10
   dans $10FEE1, le HLE y met 11. Vérifier la phase des VBlank et du premier
   SYSTEM_IO avant de modifier cette valeur. Le BIOS garde D0 à 2 si
   $D00043 est non nul, même en présence de crédits. Le HLE choisit 3 dès
   qu’un compteur est non nul. Contrôler aussi les effacements à $10FDB6.
   Préserver le chemin euro de Metal Slug. Éviter les conditions sur le jeu
   ou le numéro de trame.
2. Porter la gestion des crédits séparés dans `bios_system_io`. À $C1177A
   le BIOS US v2 filtre chaque bit Start par son compteur $D00034 ou $D00035
   lorsque le paiement est actif. Le chemin partagé actuel annule Start 2
   si $10FDAF vaut 1. Vérifier la sélection par configuration du cabinet.
   Suivre le rappel cartouche $128 jusqu’au retour $C11752. Le chemin INT1
   simule encore seulement son coût. Le retour HLE efface les deux soldes
   et les reliquats. Le BIOS US v2 débite en BCD les joueurs concernés
   ($C12900). Porter aussi CREDIT_CHECK et CREDIT_DOWN séparés ($C117B6,
   $C117F6, $C12988). Tester les deux joueurs, le maintien d’une pièce,
   le tarif par monnayeur, le jeu gratuit et les retenues BCD. Examiner le
   cumul possible entre `hle_coin_tick` et le traitement de SYSTEM_IO.
3. Rendre les reprises déterministes. Dans `neogeo.c`, `ng_save/ng_load`
   sauvegardent la carte et les CPU mais omettent les champs mutables de
   `NgBiosHle` (menu, curseurs, échéances, crédits, rappel et pile).
   Isoler un état sans pointeurs, le restaurer à chaque fork et tester deux
   branches rejouées dans les deux ordres. Vérifier le format des sauvegardes
   de deepeel et les deux écrivains NGB3 (`neogeo_host.c` et
   `src/mach/neogeo_machine.c`) avant de changer la taille de `NgSnapshot`.
4. Compléter les services encore vides. READ_CALENDAR US v2 ($C12CF6)
   publie année, mois BCD, jour, jour de semaine, heure, minute, seconde
   en $10FDD2–D8. Partir de `ng_rtc_calendar`, vérifier SETUP_CALENDAR
   ($C12D70), les effets série et les cycles. Inventorier ensuite les
   `TRACE_UNPORTED` effectivement atteints, dont carte mémoire et MESS_OUT.
5. Ajouter des tests synthétiques sans ROM distribuée. Refaire la fenêtre
   556–720, puis comparer image, WRAM, VRAM, palettes et PC à BizHawk sur
   tout Top Hunter sans NGB2. Garder le rejeu avec profil comme témoin.
   Revalider Metal Slug 5776M sur 35 389 trames après résolution TASVideos,
   en particulier 5400–6000, 7453 et 23855. Comparer ensuite le PCM au
   même point de départ. Relancer la campagne de compatibilité et
   `ctest --test-dir build --output-on-failure`. Distinguer les écarts
   ponctuels des divergences durables et consigner le premier écart de
   chaque domaine. Aucun de ces contrôles finaux n’a été fait dans cette passe.

## Relance et crédits séparés — suite du 2026-12-13

Le point 1 et une partie du point 2 ont été repris dans
`../m0boy/targets/neogeo/runtime/neogeo_bios_hle.c`. La sélection des
crédits séparés suit la table de configuration du BIOS (`cfg_us` pour
`us` et `us-v2`). La région seule ne suffit pas, par exemple `us-e`
emploie la table euro. Seul US v2 a servi de référence ici.

À 559 puis 560, le compteur long $10FE88 du BIOS réel passe de 4 à 5
et $10FEE1 de 10 à 9. Avant correction le HLE passait de 3 à 4 et de
11 à 10. Les deux chemins font donc un pas de SYSTEM_IO dans cet
intervalle. La relance à crédits séparés initialise les deux compteurs
à 4 et 10. Le test de $D00043 précède celui des soldes. Le code de
transition déjà exécuté à $C11286 efface $10FDB6–BD puis publie D0 à
$C112B2. Le HLE laisse ces écritures à ce code.

Le chemin direct de SYSTEM_IO filtre les deux bits Start séparément,
puis débite les bits acceptés dans $10FDB4 au retour de la cartouche.
CREDIT_CHECK compare chaque demande $10FDB0–B1 au solde correspondant.
CREDIT_DOWN soustrait ces montants en BCD avec un plancher à zéro.
Le jeu gratuit désactive le contrôle des soldes et le débit.
Le test sans ROM `neogeo_credits` couvre les deux services, la retenue
décimale, le solde insuffisant, le jeu gratuit et les deux Start simultanés
avec un seul solde P2. Il simule le retour du rappel à $C11752.

La gestion reste partielle. Vérifier les statistiques en SRAM et le coût
des services, le rappel depuis INT1, les impulsions maintenues et les
tarifs des deux monnayeurs avant de clore le point 2.

### Top Hunter sans profil après correction

La base TASVideos locale confirme de nouveau 6651M / 9785S, BizHawk
2.9.1, 43 666 trames. Même commande HLE que ci-dessus, sortie temporaire
`/tmp/ng-new.dsy`, comparaison à la capture US v2 `/tmp/ng-real.dsy`
par numéro de trame, sans image. Les valeurs suivantes décrivent le
runtime m0boy.

- À 569, $10FEE1 vaut 0. À 570, les deux machines donnent $10FD80–81 =
  82 03, $10FDAE–AF = 02 02, $10FDB4 = 02, $10FEE1 = 01, $D00034–35 =
  00 00 et PC = $000CDC. Le HLE reste en requête 3 de 570 à 720 inclus.
- De 561 à 590, les premiers $F000 octets de WRAM concordent. Les zones
  hautes divergent encore (70 octets à 570). En VRAM les écarts tombent
  à deux octets à 561 (offsets $9EC0–C1 à 570), passent à six à 577–578
  puis reviennent à deux.
- À 591, premier écart de cette fenêtre sous $10F000, notamment $1003BD
  (28 côté BIOS réel, 00 côté HLE). La VRAM diverge durablement avec
  721 octets différents à 591 et 1 170 de 618 à 720. Décaler le HLE
  d’une trame dans chaque sens à 591 donne 2 869 et 2 837 écarts.
  Les palettes concordent de 556 à 720 sauf à 594 (10 octets).

Prochaine comparaison ciblée sur 590–591 : tracer les écritures à
$1003BD et leurs sources, relever les entrées et les registres 68000
avant la transition. Le démarrage de P2 est débloqué. La synchronisation
complète, le contrôle BizHawk, le PCM et la non-régression Metal Slug
restent à établir.

Après reconstruction, `ctest --test-dir build --output-on-failure -j6`
donne 238 réussites, aucun échec et un test ignoré (`lr_gambatte_parity`).

### Verdict du rejeu visuel — 2026-12-13

**Top Hunter reste désynchronisé.** L’utilisateur a constaté une
désynchronisation manifeste en regardant le TAS 9785S dans deepeel
avec le BIOS HLE US v2 corrigé, sans profil de démarrage. Le rejeu a
été arrêté à sa demande.

La correction permet à P2 de démarrer à 570. La comparaison à 591
porte sur deux exécutions dans m0boy. La première trame de divergence
par rapport à BizHawk reste inconnue.

### Top Hunter — table de sinus du BIOS, 2026-12-13

L’utilisateur confirme que le film se synchronisait avec le BIOS réel,
comme Metal Slug. Pour isoler la différence, reprendre les deux commandes
US v2 ci-dessus avec `DEEPEEL_DSY_FROM=589` et `--dsy-events`. La base
TASVideos confirme 9785S / 6651M, BizHawk 2.9.1, 43 666 trames.

À 591, la cartouche charge $C04000 dans A0 à $079286. À $07934E,
elle lit le mot $C04080. Le BIOS réel fournit 1 et le HLE fournissait
0. La valeur 1 déclenche le SWAP à $079358 qui reconstitue 65536.
Le même calcul de coordonnées utilise la table à $07932A. L’écriture
du mot $0028 à $1003BC explique le premier écart observé à $1003BD.

Le HLE de m0boy génère désormais les 256 mots de $C04000–$C041FF
par rotation en virgule fixe. La cartouche gère le signe. Chaque
demi-tour reprend les mêmes amplitudes, avec le maximum codé 1 et
deux valeurs particulières aux indices 94 et 110. Le test sans ROM
`neogeo_tables` relit les mots sur le bus 68000 et contrôle le CRC32
des 512 octets dans l’ordre du bus ($97591B31, BIOS US v2).

Avec la seule table de sinus, les deux machines écrivent $28 à
$1003BD à 591. À 591, 720, 1 000, 1 500 et 1 800 il reste deux octets
d’écart en VRAM. À 1 837 les temporisations des objets divergent
($1020E0 = 11 contre 28, $1029E0 = 4 contre 28 en décimal). À 2 000,
1 513 octets de VRAM diffèrent.

### Top Hunter — tirages pseudo-aléatoires

La routine à $002474 utilise l’octet bas du compteur $108C32 comme
indice dans la permutation de $C04200 à $C042FF, ajoute sous condition
le mot $108C9A puis incrémente le compteur. Le HLE renvoyait toujours
zéro lors de la lecture à $002482. La permutation est identique dans
`sp1-u2`, `sp-s2.sp1`, `sp-e.sp1` et `sp-j2.sp1`. Le HLE expose les
256 valeurs fixes et laisse la cartouche gérer son propre compteur.
Le test `neogeo_tables` vérifie également cette plage (CRC32 $05774A7F).

### Reprise prioritaire — comparer toute l’interface BIOS depuis le TAS

Partir du rejeu **avec BIOS réel** comme référence dans m0boy. Lancer
9785S deux fois depuis le reset avec les commandes US v2 ci-dessus,
mêmes entrées, RTC, réglages et état initial de SRAM, sans profil.
Résoudre d’abord le film avec `build/deepeel tasdb emu "$cart" 43666`.
Conserver la référence même après le premier écart du HLE. Elle fournit
l’inventaire des accès utilisés plus tard dans le film.

1. **Lectures directes.** Journaliser côté 68000 les lectures de données
   dans le domaine BIOS, y compris les vecteurs remappés. Relever trame,
   cycle, PC de l’instruction, adresse CPU, offset physique, taille et
   valeur. Distinguer les lectures de la cartouche des lectures internes
   du BIOS et des fetchs d’instructions. Agréger par site et offset avec
   nombre, première et dernière occurrence. Comparer les valeurs servies
   par le HLE dès le premier passage. Les tables $C04000 et $C04200
   montrent pourquoi tracer les seuls appels ne suffit pas.
2. **Entrées et sorties.** À chaque passage cartouche → BIOS, IRQ comprise,
   relever PC, adresse de retour, D0–D7, A0–A7, SR, pile, banques, état
   des IRQ et cycle carte. Empiler les appels imbriqués et les rappels
   BIOS → cartouche (dont $128). Comparer au retour les registres,
   les modifications de WRAM/SRAM, les accès aux ports, les effets vidéo
   et audio, les acquittements et le temps écoulé jusqu’au RTS, RTE ou
   saut de transfert. Inclure les services HLE interceptés en C, dont
   les écritures directes peuvent échapper au journal du bus. Comparer
   aussi les instantanés mémoire aux frontières de chaque service.
3. **Comparaison.** Aligner par appelant, service, profondeur et occurrence.
   Distinguer une entrée déjà différente, une sortie incorrecte et un
   décalage temporel. Un VBlank franchi pendant un appel peut changer
   la trame de lecture du pad. Conserver le premier écart avec son contexte
   et contrôler la prochaine transition commune. Après divergence de
   chemin, deux événements de même rang peuvent être sans rapport.
4. **Implémentation.** Pour une fenêtre courte, utiliser `--dsy-events`
   et `DEEPEEL_DSY_FROM` (domaine `ng_events`, lignes de 28 octets dans
   `src/mach/neogeo_dsy.c`). Pour tout le film, filtrer en amont et
   conserver un tampon circulaire autour du premier écart. Associer le PC
   dès le début de l’instruction dans `neogeo.c`, car NG_EXEC est émis
   en fin d’instruction. Instrumenter aussi `ng_bios_hle_step` dans
   `../m0boy/targets/neogeo/runtime/neogeo_bios_hle.c`. Ce comparateur
   reste à construire.
5. Corriger le premier écart causal dans le service ou la table commune,
   ajouter un test sans ROM et rejouer depuis le reset. Ne pas injecter
   les sorties enregistrées dans le HLE. Vérifier ensuite Metal Slug euro,
   puis les images et le PCM face à BizHawk. La parité sur un TAS couvre
   les chemins qu’il emprunte. Les autres variantes et les erreurs
   communes aux deux exécutions m0boy demandent des contrôles distincts.

### Dernier contrôle avant reprise

Après les deux corrections, comparaison par numéro de trame de
`/tmp/threal.dsy` et `/tmp/thcheck.dsy` (fichiers temporaires, sans image).
**De 561 à 2 800 inclus**, aucune différence de palette ni de WRAM
sur $100000–$102FFF. À 1 837 et 2 000, seuls deux octets de VRAM
diffèrent. Sur toute la fenêtre, 31 trames présentent des écarts de
VRAM en dehors de $9EC0–$9EC1, la dernière à 2 063. À 2 800, il reste
89 octets différents sur l’ensemble de la WRAM. Pour la reprise,
caractériser les écarts dès 561, puis prolonger au-delà de 2 800.
Les tests `neogeo_tables` et `neogeo_credits` passent. La synchronisation
des 43 666 trames, le PCM et la non-régression Metal Slug restent à vérifier.

### Metal Slug — comparaison BIOS euro et HLE après correction des tables

Référence m0boy `e5b1ade`. La base locale TASVideos résout 5776M /
8813S, BizHawk 2.9.1, 35 389 trames. Les deux rejeux appliquent les deux
réglages de compatibilité et le même RTC (1262304000). Aucun profil de
démarrage. Pour reproduire depuis le dépôt deepeel, avec Bash :

```bash
cart="$HOME/Téléchargements/mslug.zip"
film=build/tasdb/movies/753/5776M/mamuuuut-metalslug.bk2
build/deepeel tasdb emu "$cart" 35389 || exit 1
out=$(mktemp -d)
echo "$out"
for mode in real hle; do
    bios=(--bios-hle euro)
    if [[ $mode == real ]]; then
        bios=(--bios "$HOME/Téléchargements/neogeo.zip" --bios-key euro)
    fi
    DEEPEEL_DSY_FRAMES=35389 build/deepeel neogeo explore "$cart" \
        --tas "$film" --replay-only "${bios[@]}" --dsy "$out/$mode.dsy" \
        --dsy-no-image --max-total 0
done
```

Comparer les domaines DSY par numéro de trame à partir de 570.
À 570, 2 434 octets de VRAM diffèrent, puis un à 578 et aucun à
600, 720 et 1 200. À 720, la WRAM diffère de quatre octets, tous à
partir de $10F000. À 1 200, elle diffère de 24 octets, dont un sous
$10F000. L’égalité de la VRAM ne garantit donc pas celle de la machine.

**Résultat sur les 34 820 trames de 570 à 35 389 incluses** dans m0boy,
après appariement par numéro de trame :

| Domaine | Trames différentes | Dernier écart |
|---|---:|---:|
| Palette | 0 | aucun |
| VRAM | 33 | 1 932 |
| PC du 68000 | 1 580 | 2 163 |
| WRAM $100000–$10EFFF | 620 | 2 164 |

Ces quatre domaines concordent donc de 2 165 à la fin, notamment sur
5 400–6 000, à 7 453 et à 23 855. La WRAM complète et la SRAM diffèrent
à chaque trame comparée. À 6 000, $10FEE4 vaut $0A avec BIOS et $26 en
HLE, et $10FF01–03 vaut C1 7E F0 contre 00 00 00. Il reste 4 octets
différents en WRAM et 23 en SRAM à 35 389. Ces captures ne contiennent
ni image ni PCM et ne constituent pas une nouvelle comparaison à BizHawk.

Pour la reprise, appliquer le comparateur d’accès BIOS décrit plus haut
**aux deux films**, en gardant Metal Slug euro comme témoin de Top Hunter
US v2. Examiner en priorité le démarrage jusqu’à 2 164, puis les écritures
persistantes en SRAM. Conserver la plage 2 165–35 389 comme contrôle de
non-régression des quatre domaines. La suite CTest donne 239 réussites,
aucun échec et un test ignoré (`lr_gambatte_parity`).

### Top Hunter US v2 — contrôle au-delà de 2 800

La base TASVideos associe les 43 666 trames de `tophuntr.zip` à 6651M /
9785S (BizHawk 2.9.1). Rejeu de la publication depuis le reset dans
m0boy, deux réglages de compatibilité, RTC 1262304000, sans profil.
Le comparateur lit les deltas depuis le début de chaque DSY3 et exige
chaque numéro de trame de la fenêtre, bornes incluses. La colonne
`different since` indique le début de la dernière série ininterrompue
d’écarts si la dernière trame diffère.

```bash
cart="$HOME/Téléchargements/tophuntr.zip"
film=build/tasdb/movies/757/6651M/mcbobx-tophunterroddyandcathy-1player.bk2
build/deepeel tasdb emu "$cart" 43666 || exit 1
out=$(mktemp -d)
echo "$out"
for mode in real hle; do
    bios=(--bios-hle us-v2)
    if [[ $mode == real ]]; then
        bios=(--bios "$HOME/Téléchargements/neogeo.zip" --bios-key us-v2)
    fi
    DEEPEEL_DSY_FRAMES=43666 build/deepeel neogeo explore "$cart" \
        --tas "$film" --replay-only "${bios[@]}" --dsy "$out/$mode.dsy" \
        --dsy-no-image --max-total 0 || exit 1
done
python3 tools/neogeo_compare.py "$out/real.dsy" "$out/hle.dsy" 561 43666
```

#### Borne du nettoyage vidéo

Dans m0boy `e5b1ade`, le HLE conserve au mot VRAM $4F60 la valeur
$4F60 du test mémoire. Le BIOS US v2 y écrit zéro aux trames 280 et
556, en laissant $FFFF au mot précédent et $4F61 au suivant. C’est
l’écart permanent aux offsets DSY $9EC0–$9EC1 du début de Top Hunter.
Même observation en euro avec Metal Slug à 280 et 565, puis le jeu
réécrit ce mot à 571. Dans `neogeo_bios_hle.c`, `boot_vram` efface
désormais les mots pairs jusqu’à $4F60 inclus. Le test sans ROM
`neogeo_tables` vérifie les trois mots après `ng_bios_hle_boot`.

#### Divergence de trajectoire à 3 828

Après le seul correctif VRAM, les écarts de VRAM restent ponctuels
jusqu’à 3 733. Les trames 3 734–3 827 sont identiques dans ce domaine.
Pour isoler la bifurcation, reprendre les deux commandes avec
`DEEPEEL_DSY_FROM=3825 DEEPEEL_DSY_FRAMES=3829` et `--dsy-events`.
Dans `ng_events`, les lectures précèdent le `NG_EXEC` de leur instruction.

- À 3 828, le 68000 lit à $003E2C l’octet $C030FA, soit $3A avec
  le BIOS US v2 et zéro en HLE. Après le retour, le jeu compare D7
  ($0030) à D0 en $052360. Le branchement signé en $052362 mène
  à $0523A8 avec le BIOS. Le HLE passe par $052364 vers $052458.
- À 3 886 apparaissent les premiers écarts sous $103000, en $1007A4
  et $1029A6. Les deux palettes actives divergent à 3 922 (14 octets).
  À 3 960, la VRAM diffère de 1 447 octets après correction du mot
  $4F60.

La table $C03000–$C03FFF contient les distances arrondies à l’entier
le plus proche pour deux coordonnées de 0 à 63. L’index est
`64*y + x`, donc $FA correspond à (58, 3). Les 4 096 valeurs calculées
concordent avec `sp1-u2`, `sp-s2.sp1`, `sp-e.sp1` et `sp-j2.sp1`.
Le HLE génère la table en arithmétique entière. Pour chaque ligne,
il augmente la distance r tant que `r*(r+1) < x*x + y*y`.
Le test `neogeo_tables` contrôle $C030FA et le CRC32 $6CCF872C
dans l’ordre des octets du 68000.

#### Résultat après les deux corrections

Les deux rejeux vont jusqu’à 43 666. Sur les **43 106 trames de 561
à 43 666 incluses**, les entrées concordent. Les écarts suivants sont
mesurés entre le BIOS US v2 et le HLE dans m0boy, sans image ni PCM.
La dernière colonne donne le début de la série qui se prolonge sans
interruption jusqu’à la fin.

| Domaine | Trames différentes | Premier écart | Écart continu depuis |
|---|---:|---:|---:|
| Palette (active ou complète) | 30 294 | 8 089 | 14 948 |
| VRAM | 31 688 | 577 | 12 069 |
| PC du 68000 | 22 417 | 562 | — |
| WRAM $100000–$102FFF | 31 601 | 8 704 | 12 068 |
| WRAM $100000–$10EFFF | 31 697 | 609 | 12 068 |
| WRAM complète, SRAM et ZRAM (chacune) | 43 106 | 561 | 561 |

À 3 960, la VRAM et la WRAM sous $10F000 concordent désormais.
Jusqu’à 12 000, les deux octets de palette différents à 8 089 et
les écarts de WRAM sous $103000 à 8 704 et 11 365 disparaissent
dès la trame suivante.

**Top Hunter reste désynchronisé.** À 12 068, seul $10008E diffère
sous $10F000 ($01 avec BIOS, $00 en HLE). Le PC vaut $00407E avec
BIOS et $000CD0 en HLE, juste avant la boucle $000CDC–$000CE0
qui teste cet octet. À 12 069, 481 octets de VRAM diffèrent.
De 12 069 à 12 073, la VRAM et les 12 premiers Kio de WRAM avec
BIOS à la trame F correspondent exactement au HLE à F−1. À 12 200,
ce décalage laisse déjà 583 octets différents en VRAM. Décaler le
film ne résout donc pas le problème.

**Témoin Metal Slug euro.** Nouveau rejeu HLE jusqu’à 35 389,
comparé à la référence BIOS précédente de 570 à la fin. Les quatre
comptages et derniers écarts du tableau Metal Slug sont inchangés.
À la fin, il reste quatre octets de WRAM et 23 de SRAM différents.
CTest donne 239 réussites et un test ignoré (`lr_gambatte_parity`).

#### Reprise — durée de SYSTEM_IO et VBlank à 12 068

Avec `--dsy-events`, `DEEPEEL_DSY_FROM=12065` et
`DEEPEEL_DSY_FRAMES=12069`, mesurer dans `ng_events` la différence
de cycles entre les événements 68000 `NG_EXEC` à $C0044A et $000E8E
(appel depuis $000E88). Ce sont des repères de fin d’instruction.

| Trame | BIOS US v2 | HLE | Avance du HLE sur cet intervalle |
|---|---:|---:|---:|
| 12 065 | 3 970 | 3 830 | 140 |
| 12 066 | 4 018 | 3 878 | 140 |
| 12 067 | 4 000 | 3 830 | 170 |
| 12 068 | 3 988 | 3 878 | 110 |
| 12 069 | 3 970 | 3 830 | 140 |

À 12 068, le HLE efface $10008E au cycle 2 446 792 700,
16 cycles avant le dernier événement 68000 de la trame. Avec le BIOS,
le jeu atteint $00407E au début de 12 069. L’interruption incrémente
alors $10008E de 1 à 2 avant sa remise à zéro, contre 0 à 1 en HLE.
Cela explique la mise à jour supplémentaire du jeu en HLE.

Comparer les chemins de `bios_system_io` aux blocs exécutés dans
le BIOS US v2 sur ces cinq appels, y compris les conditions de retour.
Les écarts varient selon la trame. Éviter une compensation constante
et vérifier les mêmes intervalles en euro avant de modifier le coût
d’un chemin partagé.

#### Décomposition de SYSTEM_IO sur US v2 et témoin euro

Les traces 68000 du BIOS US v2 et la sortie HLE de `NG_HLE_OPS=1`
avec `NG_HLE_TRACE=1` permettent de retrouver les 140 cycles communs
aux cinq appels de Top Hunter. Pour rattacher une instruction à sa
durée dans cette série, soustraire son repère `NG_EXEC` de celui du
PC suivant. Par exemple, de $C0044A à $C1167A, le saut prend 12 cycles.

| Chemin observé dans m0boy | Variation du coût HLE en cycles |
|---|---:|
| Initialisation des deux passages, $C1275C–$C12786 | +8 |
| Vérification des deux compteurs même sans impulsion, $C1289C–$C128AA | +54 par joueur |
| $C12BFA, BNE court non pris quand $10FDBB vaut 1 | −2 |
| $C12C0C, comparaison du mot $000108 à 2 puis BNE pris | +26 |

Le HLE US v2 parcourt les états $10FDBA/B et les soldes BCD
$D00034/35. Les deux passages repartent du tarif $D0003A.
Un état égal à 2 sélectionne $D0003E. La boucle retire le seuil
tant que le reliquat suffit, avec saturation du solde à $99.
Par prudence, un seuil nul laisse le reliquat intact. Le menu
conserve son propre comptage des pièces. En jeu, SYSTEM_IO traite
seul les impulsions sur cette variante. Le cas où $000108 vaut 2
et appelle $C12C24 reste à porter.

Les 30 cycles variables viennent du compteur de répétition de P1
à $10FD99. Après 12 065 il vaut 1 avec BIOS et 2 dans l’ancienne
capture HLE. Le passage par $C18722–$C18734 remplace le CLR de
$C18736 à 12 067 avec BIOS et à 12 068 en HLE. Le test
`neogeo_credits` initialise les compteurs dans la phase du BIOS
et vérifie les quatre durées de 12 066 à 12 069, les reliquats,
la saturation et une pièce maintenue trois trames.

**Metal Slug euro.** Sur 12 065–12 069, mesurer du même $C0044A
au retour $000946. Avant modification, BIOS et HLE donnent tous deux
3 824, 3 806, 3 854, 3 836 et 3 824 cycles. Le BIOS prend le BEQ
en $C12BFE pour P1 et saute le test de P2. Il passe directement
à $C12C18 après le compteur, sans comparaison du mot $000108.

#### Arrêt et reprise — régression à 2 438

**Travail expérimental non validé.** La version avec les nouveaux
chemins de SYSTEM_IO et les compteurs de répétition encore initialisés
à 6 régresse sur Top Hunter. Sur 561–3 960, les entrées concordent,
mais la WRAM sous $103000 diverge dès 2 438, la VRAM en continu dès
2 439 et la palette en continu dès 3 393. À 3 960, 1 721 octets
diffèrent sous $103000 et 6 734 en VRAM. La correction de 12 068
reste donc à démontrer.

Dans la référence US v2, $10FD99 et $10FD9F passent de 8 à 5 entre
556 et 559. Le HLE les initialisait à 6 à 559. Le dernier changement
local dans `hle_menu_launch` les initialise à 5 pour US v2.
Les tests ciblés `neogeo_credits` et `neogeo_tables` passent.
Les rejeux avec cette dernière modification et la suite CTest ont été
interrompus. Reprendre par une comparaison depuis le reset jusqu’à
3 960 puis isoler les accès à $10008E et les appels SYSTEM_IO autour
de 2 438 avant de poursuivre jusqu’à 12 068. Revalider aussi le
témoin euro après modification.

#### Reprise — passage du menu et frontière de trame à 2 438

Les deux films sont résolus par `tasdb emu` (BizHawk 2.9.1,
publications 6651 et 5776). Sur Top Hunter sans profil, le HLE
retrouve les deux compteurs à 5 à la trame 559, puis à 4, 3, 2, 1
et 0 jusqu’à 564 comme le BIOS. Le test `neogeo_credits` passe
désormais par SYSTEM_RETURN et la boucle du menu synthétique pour
vérifier les deux compteurs à la relance (5 en US v2, 6 en euro).

En reprenant les commandes Top Hunter depuis le reset avec
`DEEPEEL_DSY_FROM=2435 DEEPEEL_DSY_FRAMES=2441` et `--dsy-events`,
extraire les repères de chaque capture ainsi :

```bash
build/deepeel desync events "$capture" --exec --device main \
    --address 0xc0044a --address 0xe8e --address 0x407e
build/deepeel desync events "$capture" --writes --device main --address 0x10008e
```

Les sept durées de SYSTEM_IO concordent dans m0boy (3 968, 3 988,
3 998, 3 988, 3 968, 3 986 et 3 970 cycles). À 2 438, le HLE
a déjà 6 cycles de retard à $C0044A. Après le retour d’interruption,
le BIOS reprend à $000CDC et le HLE à $000CE0. Le HLE exécute
donc un branchement de plus avant la lecture à $000CDC.

| Repère | BIOS US v2 | HLE |
|---|---:|---:|
| $000E8E | 494 097 718 | 494 097 724 |
| $000CDC après interruption | 494 097 890 | 494 097 906 |
| $00407E | 494 290 884 | 494 290 900 |
| Écriture de zéro à $10008E | 494 290 956 | 494 290 972 |

Cette dernière écriture termine 2 438 avec le BIOS et passe à
2 439 en HLE, avant l’incrément du compteur au cycle 494 296 654.
L’écart sous $103000 se limite à 2 438 sur les 3 400 trames de
561 à 3 960. Les entrées et les palettes concordent partout, la
VRAM diffère cinq fois, la dernière à 3 403. À 3 960, il reste
80 octets différents en WRAM complète, 26 en SRAM et 3 en ZRAM.

#### Top Hunter — la divergence à 12 068 disparaît

Nouveau rejeu HLE depuis le reset, sans NGB2, arrêté à 12 100 et
comparé à la capture BIOS US v2 complète. Sur les 11 540 trames
de 561 à 12 100, les entrées et les deux palettes concordent.
La VRAM diffère sur 11 trames (première à 606, dernière à 11 364).
Sous $103000, seul l’écart à 2 438 subsiste. Sous $10F000, on
compte 16 trames différentes, la dernière à 11 843. Le PC principal
diffère sur 6 911 trames. À 12 100, les écarts restants portent sur
121 octets de WRAM, 27 de SRAM et 5 de ZRAM.

Une seconde capture avec événements sur 12 065–12 069 confirme les
cinq durées de la colonne BIOS US v2 ci-dessus en HLE. À 12 068,
les deux exécutions entrent à $C0044A au cycle 2 446 595 488 et
laissent $10008E à 1. À 12 069, elles atteignent $00407E aux cycles
2 446 792 732 (BIOS) et 2 446 792 742 (HLE). Dans les deux cas,
l’interruption porte le compteur à 2 avant sa remise à zéro, aux
cycles 2 446 802 654 et 2 446 802 664 respectivement.

**Témoin Metal Slug euro.** Rejeu HLE depuis le reset avec événements
sur 12 065–12 069. Les cinq cycles d’entrée et les cinq durées
jusqu’à $000946 concordent avec la référence euro. Entrées, PC
principal, palettes, VRAM et WRAM sous $10F000 concordent sur ces
cinq trames. CTest donne 240 réussites et un test ignoré
(`lr_gambatte_parity`).

**Suite.** Reprendre les commandes des deux films complets avec le
HLE actuel et les références BIOS existantes. Vérifier Top Hunter
au-delà de 12 100 jusqu’à 43 666 et Metal Slug hors de la fenêtre
contrôlée jusqu’à 35 389. La disparition du décalage à 12 068 ne
suffit pas à conclure à la synchronisation du film entier.
