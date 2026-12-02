# Matrice de compatibilité : émulateurs d'enregistrement, par plateforme

Généré par `tools/compat_table.py` d'après `tools/compat_matrix.py` (rejeu des films TASVideos locaux contre l'émulateur source). Observations de l'outil (RAM à zéro, profils `profiles/compat`), **pas** des mesures de matériel.

- 🟢 **S** : synchro confirmée contre l'émulateur réel (deux films concordants, ou le seul film disponible).
- 🟠 : partielle (divergence tardive ou transitoire, résultats mêlés) ou **non établie** (pas d'oracle sur ce poste, ROM absente, film trop court).
- 🔴 : désynchro franche (divergence soutenue ou dès les premières trames).

**Critère d'écran** (`src/core/screencmp.h`, `desync run`) : quand les deux cœurs fournissent leur écran (cœurs BizHawk), le verdict vient de la comparaison trame par trame, pas de la RAM : une trame est « écartée » si au moins 5 % de ses pixels diffèrent de plus de 16 par canal (`--screen-pct`, `--screen-tol`). Moins de 3 trames écartées d'affilée et écran final égal : 🟢 (un octet de RAM qui diffère ne suffit pas) ; série de 3 à 29 qui se résorbe : 🟠 ; 30 d'affilée ou écran encore écarté à la fin : 🔴. Seuils estimés par l'outil, à ajuster sur mesures.

Un émulateur s'arrête après 2 synchros confirmées (au plus 3 essais). Les résultats « erreur » (autre version de ROM, format de film) ne comptent pas comme essai.

## GB

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 2.2.1 | 5867S | 5867S : diverge trame 16 (1 o., sustained) |
| 🟠 | BizHawk 2.3 | 3746M | 3746M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.3.0 | 6012S | 6012S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.3.1 | 4042M, 6442S, 6479S | 4042M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 6442S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 6479S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.5.1 | 4315M, 6911S | non testable : desync run: m0boy exited 1, see m0boy.log |
| 🟠 | BizHawk 2.9.1 | 6596M, 9725S | 6596M : diverge trame 731 (1 o., transient); 9725S : diverge trame 731 (1 o., transient) |
| 🟠 | VBA-rr | 1328M, 1503M, 1608M, 2328S, 2624S, 2633S, 2808S, 2812S, 3026S, 330M, 3535S, 657S, 1122M, 1481S, 1966M, 1970S, 1980S, 2021M, 2076M, 3453S, 3497S, 3579S, 3637S, 387M, 466M, 718S, 719S, 720S, 822M, 962S, 1147M, 1202M, 1564M, 1721M, 1886M, 1975S, 2093S, 2728S, 2971S, 2975S, 3299S, 3546S | non testable : desync run: unsupported movie timeline: xenos-sml.vbm |
| 🟠 | VBA-rr svn480 | 1968S, 1580S | non testable : desync run: unsupported movie timeline: Swordless Link - Link's Awakening (J).vbm |
| 🟠 | VBA-rr v21-interim | 1607M | non testable : desync run: unsupported movie timeline: mugghard-supermarioland.vbm |
| 🟠 | VBA-rr v24 | 2091M, 3674S | non testable : desync run: unsupported movie timeline: muggv3-supermarioland.vbm |
| 🟠 | VBA-rr v24 svn391 | 2651M, 4304S | non testable : desync run: unsupported movie timeline: muggmasterjunv1-supermarioland2.vbm |
| 🟠 | lsnes (gamebatte svn537) | 6354S | non testable : desync run: no bundled gb reference driver for lsnes (gamebatte svn537) |

## GBC

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🟠 | BizHawk 2.10 | 9636S | 9636S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.3 | 4017M, 4084M | 4017M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 4084M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.3.0 | 6472S, 6567S | 6472S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 6567S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.3.2 | 4015M, 6395S | 4015M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 6395S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.4.1 | 4285M, 6746S, 4929M | 4285M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 6746S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 4929M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | BizHawk 2.4.2 | 4256M, 6793S, 6796S | non testable : desync run: m0boy exited 1, see m0boy.log |
| 🟠 | BizHawk 2.5.1 | 4326M, 4372M, 6905S, 6982S | non testable : desync run: m0boy exited 1, see m0boy.log |
| 🟠 | BizHawk 2.5.2 | 4465M, 7090S, 7097S, 7440S | non testable : desync run: m0boy exited 1, see m0boy.log |
| 🟠 | BizHawk 2.6.2 | 4498M, 7127S | non testable : desync run: m0boy exited 1, see m0boy.log |
| 🟠 | BizHawk 2.8 | 5399M | non testable :   (run `deepeel tasdb sync --systems <SYS>` first) |
| 🟠 | BizHawk 2.8.0 | 8344S | non testable :   (run `deepeel tasdb sync --systems <SYS>` first) |
| 🟠 | BizHawk 2.9.1 | 6237M, 9293S, 8500S | 6237M : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 9293S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer); 8500S : non concluant (écart dès la trame 1, état de départ du harnais à confirmer) |
| 🟠 | VBA-RR v23.6 svn480 | 4084S, 4126S | non testable : desync run: unsupported movie timeline: tzg_gold_coincase.vbm |
| 🟠 | VBA-rr | 1123S, 564M, 1161S, 1169M, 1292M, 1462M, 1538S, 2016S, 2031S, 2077M, 2249S, 2565S, 3102S, 3640S, 599M, 863M | non testable : desync run: unsupported movie timeline: PokeGold.vbm |
| 🟠 | VBA-rr v22 | 4133S | non testable : desync run: unsupported movie timeline: Legend of Zelda, The - Link's Awakening DX  |
| 🟠 | VBA-rr v23.6 svn480 | 2628M, 4350S | non testable : desync run: unsupported movie timeline: bobmario511v2-linksawakeningdx-glitched.vbm |
| 🟠 | lsnes rr1-Î18Îµ2 (libgambatte SVN364) | 2504M, 4140S | non testable : desync run: no bundled gb reference driver for lsnes rr1-Δ18ε2 (libgambatte SVN364) |

## Genesis

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 1.8.1 | 4418S | 4418S : diverge trame 5 (1 o., sustained) |
| 🔴 | BizHawk 2.11 | 10042S, 6890M | 10042S : diverge trame 5 (1 o., sustained); 6890M : diverge trame 5 (1 o., sustained) |

## NES

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🟠 | 100th_Coin's Hot Swap Fork of BizHawk 2.8 | 8197S | 8197S : diverge trame 1565 (1 o., transient) |
| 🔴 | BizHawk 1.11.9.1 | 5389S | 5389S : diverge trame 2 (3 o., sustained) |
| 🔴 | BizHawk 1.13.2 | 7901S | 7901S : diverge trame 2 (3 o., sustained) |
| 🟠 | BizHawk 1.7.3 | 4382S | non testable : desync run: /home/m/dev/memscan/build/tasdb/movies/1/4382S/Super Mario Bros.bk2: no |
| 🟢 | BizHawk 2.10 | 10643S, 9753S | 10643S : S (3000 frames); 9753S : S (3000 frames) |
| 🟢 | BizHawk 2.2.2 | 6018S | 6018S : S (3000 frames) |
| 🟢 | BizHawk 2.3.0 | 6071S | 6071S : S (3000 frames) |
| 🟢 | BizHawk 2.3.1 | 6378S | 6378S : S (400 frames) |
| 🟢 | BizHawk 2.6.2 | 7205S, 7307S | 7205S : S (3000 frames); 7307S : S (1000 frames) |
| 🔴 | BizHawk 2.8 | 6028M, 6052M, 9125S | 6028M : diverge trame 6 (4 o., sustained); 6052M : diverge trame 6 (4 o., sustained); 9125S : diverge trame 6 (4 o., sustained) |
| 🟠 | BizHawk 2.9.1 | 6012M, 8415S, 8991S | 6012M : S (3000 frames); 8415S : diverge trame 35 (1 o., transient); 8991S : S (3000 frames) |
| 🟠 | BizHawk 2.9.2 - dev build | 9450S | 9450S : diverge trame 35 (1 o., transient) |
| 🟠 | BizHawk 2.9.2.0 | 9135S | 9135S : diverge trame 35 (1 o., transient) |
| 🟢 | FCEUX 2.0.0 | 3212S | 3212S : S (3000 frames) |
| 🟢 | FCEUX 2.0.2 | 1330M, 2362S | 1330M : S (3000 frames); 2362S : S (3000 frames) |
| 🟢 | FCEUX 2.1.0 | 2355S | 2355S : S (3000 frames) |
| 🟢 | FCEUX 2.1.0a | 2330S, 2344S | 2330S : S (3000 frames); 2344S : S (3000 frames) |
| 🟢 | FCEUX 2.1.1 | 1331M, 2361S | 1331M : S (3000 frames); 2361S : S (3000 frames) |
| 🟠 | FCEUX 2.1.2 | 2753S, 5426S | 2753S : S (3000 frames); 5426S : diverge trame 105 (2 o., sustained) |
| 🟢 | FCEUX 2.1.3 | 3055S, 3100S | 3055S : S (3000 frames); 3100S : S (1000 frames) |
| 🟢 | FCEUX 2.1.4a | 1962M, 3078S | 1962M : S (3000 frames); 3078S : S (3000 frames) |
| 🟠 | FCEUX 2.1.5 | 3298S, 3382S, 3507S | 3298S : diverge trame 302 (2 o., sustained); 3382S : S (3000 frames); 3507S : S (3000 frames) |
| 🟢 | FCEUX 2.2.0 | 4383S | 4383S : S (3000 frames) |
| 🟢 | FCEUX 2.2.0.2776 | 5146S | 5146S : S (3000 frames) |
| 🟢 | FCEUX 2.2.1 | 2676M, 2977M | 2676M : S (3000 frames); 2977M : S (3000 frames) |
| 🟢 | FCEUX 2.2.2 | 4444M, 4634S | 4444M : S (3000 frames); 4634S : S (400 frames) |
| 🟢 | FCEUX 2.2.3 | 1332M, 1349M | 1332M : S (3000 frames); 1349M : S (3000 frames) |
| 🟢 | FCEUX 2.3.0 | 7110S | 7110S : S (3000 frames) |
| 🟢 | FCEUX 2.3.3 | 5659S | 5659S : S (3000 frames) |
| 🟢 | FCEUX 2.4.0 | 7305S | 7305S : S (3000 frames) |
| 🟢 | FCEUX 2.6.4 | 10180S, 6555M | 10180S : S (3000 frames); 6555M : S (3000 frames) |
| 🟢 | FCEUX 2.6.5 | 8055S, 8588S | 8055S : S (3000 frames); 8588S : S (3000 frames) |
| 🟠 | FCEUX 2.6.6 | 10555S, 10708S, 6785M | 10555S : diverge trame 1 (1104 o., sustained); 10708S : S (3000 frames); 6785M : S (3000 frames) |
| 🟢 | FCEUX 2.6.6 New PPU | 10514S | 10514S : S (3000 frames) |
| 🟢 | FCEUX 2.8.0 | 10859S | 10859S : S (3000 frames) |

## PCE

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 2.3.1 | 4039M, 6490S | 4039M : diverge trame 15 (13 o., sustained); 6490S : diverge trame 15 (13 o., sustained) |
| 🔴 | BizHawk 2.4 | 4191M | 4191M : diverge trame 15 (13 o., sustained) |
| 🔴 | BizHawk 2.4.0 | 6736S | 6736S : diverge trame 15 (13 o., sustained) |

## SNES

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 2.5.2 | 6212M, 9253S | 6212M : diverge trame 28 (1 o., transient); 9253S : diverge trame 28 (1 o., transient) |
| 🔴 | Snes9x 1.43 | 360M, 716S | 360M : diverge trame 5 (4 o., sustained); 716S : diverge trame 5 (4 o., sustained) |
| 🔴 | Snes9x 1.43 v9 | 1558S, 859M | 1558S : diverge trame 5 (4 o., sustained); 859M : diverge trame 5 (4 o., sustained) |
| 🔴 | lsnes rr2-Î²23 (with SGB Core) | 4540M, 7211S | 4540M : diverge trame 62 (1 o., transient); 7211S : diverge trame 62 (1 o., transient) |

## WSWAN

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🟢 | BizHawk 1.11.6 | — | 5198S et 3199M (Rockman), 3000 trames, oracle = Cygne du BizHawk courant : même résultat que 2.2.2 (17 trames transitoires sur 3000) |
| 🟢 | BizHawk 2.2.2 | — | 3796M et 6106S (Rockman & Forte), 3000 trames, oracle BizHawk Cygne (`bizhawk_dsy ws`) : profil `bizhawk-ws.compat` (frontière de trame une trame entière plus tard) ; 17 trames sur 3000 diffèrent de 2-10 octets de WRAM (résidu de pile), toutes transitoires (observation de l'outil) |
