# Master System et Game Gear : synchronisation des rejeux

## Fidélité SMS/GG : harnais de comparaison (observations de l'outil)

`tools/gg_compare_reference.sh ROM film.bk2 frames` rejoue le même film
(.bk2 BizHawk ou log texte, chargeur `dp_sega_tas`) sur le cœur libretro
Genesis Plus GX (référence, `DP_GPGX_SO`, hors dépôt, niveau A : RAM et
rendu seulement) et sur le runtime m0boy (une frame = `GG_FRAME_CYCLES` +
`sg_sync`). Par frame : nombre d'octets différents dans la RAM de travail
(8 Kio), premier offset différent, hachier d'écran 5:5:5 des deux côtés.
Les cœurs coupent la trame différemment et les formats de pixels diffèrent :
les écarts sont des **observations**, pas la preuve d'une première
instruction divergente (comme `md_compare_reference`).

Premières observations (Sonic Blast USA, film TAS 5148M) — les premières
mesures publiées ici (divergence `$1FFE` puis ~266 octets à `$D10C` dès la
trame 4) étaient faussées par un bug du **harnais** lui-même : le callback
de fin de trame du DUT ne posait pas `machine.stop`, la boucle
d'instructions ne s'arrêtait donc jamais et le DUT courait des centaines de
trames par trame de référence. Corrigé, la mesure refaite donne :

- la trame DUT se termine par l'événement de fin de trame du runtime
  (borne de sécurité de 10 M instructions par trame, jamais atteinte) ;
- divergence RAM dès la trame 4, un seul octet (`$1FEA` = `$DFFA`, zone de
  pile/rature, valeurs changeant chaque trame des deux côtés) ;
- saut à 18 octets à la trame 14 : le DUT est **en avance** sur la
  référence (`$D10D`/`$D11B` valent 01/02 côté m0boy, 00 côté référence) ;
- corrélation croisée des RAM déchargées par trame (`DP_GG_DUMP=préfixe`,
  400 puis 3000 trames) : le meilleur alignement est constant, **référence
  trame n = m0boy trame n−1** (la référence démarre le jeu après la durée
  du BIOS, le m0boy boot sans BIOS commence une trame plus tôt) ; aucun
  dérive cumulée sur 3000 trames ;
- au meilleur alignement (`DP_GG_SHIFT=-1`) le résidu médian est de 2
  octets : les octets de haut de pile `$DFDx-$DFFF` (écrits par le BIOS de
  la référence, jamais par le boot sans BIOS — bénin) et quelques octets
  d'état constants (`$D10C` : 6 contre 22, `$D119` : 58 contre 61,
  `$DC40-$DC44`, `$D292`) cohérents avec un front de bouton posé une trame
  de jeu plus tôt pendant l'écran-titre, puis les deux cœurs stables ;
- moyenne de 37,3 octets sans décalage contre 34,8 avec `DP_GG_SHIFT=-1`
  sur 3000 trames (le décalage vaut 0 dans deux fenêtres sur onze : la
  frontière de trame exacte reste à ±1 trame).

Verdict fidélité : pas de bug d'interpréteur m0boy mis en évidence ; les
écarts s'expliquent par le chemin de boot (sans BIOS, voulu) et le
décalage d'une trame qu'il entraîne. Reste à démêler : frontière de trame
sous-trame, application exacte des entrées (front à ±1 trame).
`DP_GG_DIFF_HEX=N` détaille les premiers octets divergents,
`DP_GG_SNAP=n` décharge les deux écrans en PPM, `DP_GG_WATCH=$xxxx` suit
un mot, `DP_GG_EVERY=1` détaille chaque trame, `DP_GG_TRACE_ADDR=$xxxx`
logge le pc du DUT à chaque écriture de cet octet de RAM.

#### Alex Kidd et Sonic SMS rejoués en entier (0.251.22)

Trois corrections du harnais d'abord : le callback de ligne du DUT écrivait
`GG_ACTIVE` (192) lignes dans un tampon de 144 (profil SMS) et écrasait le
.bss de l'hôte (`g_snap` mis à zéro par `dut_row`, trouvé par watchpoint —
les tampons DUT et référence couvrent maintenant les 192 lignes) ; le
framebuffer de référence n'acceptait que 160×144 (les trames SMS 160×192 de
GPGX étaient ignorées, hachier d'écran figé) ; et l'avertissement d'identité
ROM du harnais ne se déclenchait pas (retour −1 non testé).

Identité ROM des films (J3) : les en-têtes `.bk2` SMSHawk écrivent un **MD5
sous l'étiquette « SHA1 »** (32 hex observés sur les deux films) — le
parseur `bk2.c` accepte désormais les deux longueurs et
`dp_sega_tas_rom_match` vérifie SHA-1 **ou** MD5 : « Sonic The Hedgehog
(UE).bk2 » et « The8bitbeast Sonic The Hedgehog SMS.bk2 » = MD5
`dc13a61e…` = *Sonic The Hedgehog (UE) [!].sms* ✓ ; « Alex Kidd in Miracle
World (U) (V1.0).bk2 » = MD5 `3d9a8d5c…` = *Alex Kidd in Miracle World (U)
(V1.0).sms* ✓.

Verdicts (film rejoué en entier = trames du banc == trames du film) :

- **Sonic SMS (5129S, 54153 trames)** : film complet, RAM de gameplay
  `$C000-$CFFF` **strictement identique sur 54126/54153 trames (99,95 %)** ;
  tout l'écart résiduel vivait à ≥ `$D000` (page haute : reste du
  remplissage boot et pile), 5 trames divergentes + 22 avec moins de
  8 octets. Même verdict sur le film 6255S (52590 trames, même jeu).  Le
  film n'utilise jamais la touche Pause.
- **Alex Kidd in Miracle World (5136S et 3154M, 35432 trames)** : le film
  rejoue en entier, mais la RAM de gameplay diverge par plages dès la
  trame 68 (moyenne 59 octets).  Traçage du rédacteur de `$C008`
  (`DP_GG_TRACE_ADDR` : nouveau décor du banc, log du pc à chaque octet
  changé) : `$C008` est écrit deux fois par trame (`$02EA` pose 09, `$0113`
  efface) — sa valeur au moment de l'échantillonnage fin de trame dépend du
  point de coupe, c'est un artefact de frontière sous-trame, pas un écart de
  comportement.  L'écart de progression est réel mais **transitoire** :
  à la trame 20000 les deux écrans montrent des scènes différentes (écart
  de défilement en 16×12 à la fin), et au dernier trame du film les deux
  cœurs sont revenus dans la même scène du niveau eau avec un petit
  déphasage.  Le film utilise la touche **Pause** (26 trames, à partir de
  la trame 3569, donc après le début de la divergence — la gestion du
  Pause est une chasse à part).  À démêler : échantillonnage des ports pad
  `$DC/$DD` (front TH), V-counter (`$7E/$7F`) et frontière de trame
  sous-trame ; les films suivants à comparer : 2752S/2766S (roms UE V1.1)
  et les .mmv MEKA.
