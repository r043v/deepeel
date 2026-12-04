# Matrice de compatibilité : émulateurs d'enregistrement, par plateforme

Généré par `deepeel compat table` d'après `tools/compat_matrix.py` (rejeu des films TASVideos locaux contre l'émulateur source). Observations de l'outil (RAM à zéro, profils `profiles/compat`), **pas** des mesures de matériel.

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

## GG

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🟠 | BizHawk 2.0.1 | 3483M, 5609S | non testable : desync run: no bundled gg reference driver for BizHawk 2.0.1 (give --reference CORE |
| 🟠 | Dega 1.16, MAME core | 1423M, 2405S, 2493S | non testable : desync run: unsupported movie timeline: sgrunt-sonic1.mmv |

## Genesis

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 1.8.1 | 4418S | 4418S : diverge trame 5 (1 o., sustained) |
| 🔴 | BizHawk 2.11 | 10042S, 6890M | 10042S : diverge trame 5 (1 o., sustained); 6890M : diverge trame 5 (1 o., sustained) |
| 🔴 | BizHawk 2.11.1 | 10590S, 10704S, 10705S | 10590S : diverge trame 5 (1 o., sustained); 10704S : diverge trame 5 (1 o., sustained); 10705S : diverge trame 5 (1 o., sustained) |
| 🔴 | BizHawk 2.8 | 5121M | 5121M : diverge trame 55 (10 o., sustained) |
| 🔴 | BizHawk 2.8.0 | 7988S | 7988S : diverge trame 55 (10 o., sustained) |
| 🔴 | BizHawk 2.9.1 | 6081M, 6106M, 6615M | 6081M : diverge trame 5 (1 o., sustained); 6106M : diverge trame 5 (1 o., sustained); 6615M : diverge trame 5 (1 o., sustained) |
| 🟠 | GENS | 1064M, 1845S, 1499S, 156M, 1793S, 2168S, 2169S, 2214S, 2343S, 260S, 261S, 2818S, 2887S, 2902S, 331M, 632S, 1179S, 1843S, 2342S, 370S, 3712S | non testable : desync run: no bundled md reference driver for GENS (give --reference CORE.so for a |
| 🟠 | Gens 11 svn351 | 2741M, 4514S | non testable : desync run: no bundled md reference driver for Gens 11 svn351 (give --reference COR |
| 🟠 | Gens 11a | 1387M, 1400M, 1595M, 2416S, 2460S, 2784S, 1401M, 1948M, 2410M, 2457S, 2629M, 3402S, 3994S, 4348S | non testable : desync run: no bundled md reference driver for Gens 11a (give --reference CORE.so f |
| 🟠 | Gens 11b | 1617M, 1656M, 1713M, 2468M, 2486M, 2494M, 2593M, 2744M, 2802S, 2877S, 2953S, 3422M, 3425M, 3521M, 4087S, 4110S, 4118S, 4289S, 4402S, 4515S, 5310M, 5427S, 5486S, 5639S, 1937M, 3378S, 3570M, 5702S, 8563S | non testable : desync run: no bundled md reference driver for Gens 11b (give --reference CORE.so f |
| 🟠 | Gens 11b svn341 | 4086M, 4266M, 6240S, 6655S | non testable : desync run: no bundled md reference driver for Gens 11b svn341 (give --reference CO |
| 🟠 | Gens 9 | 130M, 67S | non testable : desync run: no bundled md reference driver for Gens 9 (give --reference CORE.so for |
| 🟠 | Gens 9.5c | 1112M, 1935S, 6841S, 1066M, 1847S | non testable : desync run: no bundled md reference driver for Gens 9.5c (give --reference CORE.so  |
| 🟠 | Gens 9c | 520S | non testable : desync run: no bundled md reference driver for Gens 9c (give --reference CORE.so fo |
| 🟠 | Gens 9f | 447M, 907S | non testable : desync run: no bundled md reference driver for Gens 9f (give --reference CORE.so fo |
| 🟠 | Gens 9j | 1330S, 1508S, 712M, 826M | non testable : desync run: no bundled md reference driver for Gens 9j (give --reference CORE.so fo |
| 🟠 | Gens 9z | 1378S, 779M, 1383S, 1437S, 783M, 795M | non testable : desync run: no bundled md reference driver for Gens 9z (give --reference CORE.so fo |
| 🟠 | Gens11a | 3470S | non testable : desync run: no bundled md reference driver for Gens11a (give --reference CORE.so fo |
| 🟠 | Gens_11b | 5453M, 5504M, 5654M, 8223S, 8453S, 8498S, 8501S | non testable : desync run: no bundled md reference driver for Gens_11b (give --reference CORE.so f |
| 🟠 | gens 11b | 5906S | non testable : desync run: no bundled md reference driver for gens 11b (give --reference CORE.so f |

## NES

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🟢 | 100th_Coin's Hot Swap Fork of BizHawk 2.8 | 8197S | 8197S : S (3000 frames, screen 0.03% mean, 0/3000 frames over 5%, longest run 0; diverged (frame 1565, domain wram, byte 0x228, 0x00 / 0xf8, 1 byte(s) differ, transient)) |
| 🟠 | BizHawk 1.11.9.1 | 5389S | non testable : ROM SHA1 differs from the film header, divergence not attributable |
| 🟠 | BizHawk 1.13.2 | 7901S | non testable : ROM SHA1 differs from the film header, divergence not attributable |
| 🟠 | BizHawk 1.7.3 | 4382S | non testable : desync run: /home/m/dev/memscan/build/tasdb/movies/1/4382S/Super Mario Bros.bk2: no |
| 🟢 | BizHawk 2.10 | 10643S, 9753S | 10643S : S (3000 frames, screen 0.01% mean, 0/3000 frames over 5%, longest run 0; RAM equal); 9753S : S (3000 frames, screen 0.01% mean, 0/3000 frames over 5%, longest run 0; RAM equal) |
| 🟢 | BizHawk 2.2.2 | 6018S | 6018S : S (3000 frames, screen 0.01% mean, 0/3000 frames over 5%, longest run 0; RAM equal) |
| 🟢 | BizHawk 2.3.0 | 6071S | 6071S : S (3000 frames, screen 0.02% mean, 0/3000 frames over 5%, longest run 0; RAM equal) |
| 🟢 | BizHawk 2.3.1 | 6378S | 6378S : S (400 frames, screen 0.00% mean, 0/400 frames over 5%, longest run 0; RAM equal) |
| 🟢 | BizHawk 2.6.2 | 7205S, 7307S | 7205S : S (3000 frames, screen 0.00% mean, 0/3000 frames over 5%, longest run 0; RAM equal); 7307S : S (1000 frames, screen 0.00% mean, 0/1000 frames over 5%, longest run 0; RAM equal) |
| 🟢 | BizHawk 2.8 | 8165S | 8165S : S (1000 frames, screen 0.00% mean, 0/1000 frames over 5%, longest run 0; RAM equal) |
| 🟢 | BizHawk 2.9.1 | 6012M, 8415S | 6012M : S (3000 frames, screen 0.00% mean, 0/3000 frames over 5%, longest run 0; RAM equal); 8415S : S (3000 frames, screen 0.00% mean, 0/3000 frames over 5%, longest run 0; diverged (frame 35, domain wram, byte 0x228, 0x00 / 0xf8, 1 byte(s) differ, transient)) |
| 🟢 | BizHawk 2.9.2 - dev build | 9450S | 9450S : S (3000 frames, screen 0.00% mean, 0/3000 frames over 5%, longest run 0; diverged (frame 35, domain wram, byte 0x228, 0x00 / 0xf8, 1 byte(s) differ, transient)) |
| 🟢 | BizHawk 2.9.2.0 | 9135S | 9135S : S (3000 frames, screen 0.01% mean, 0/3000 frames over 5%, longest run 0; diverged (frame 35, domain wram, byte 0x228, 0x00 / 0xf8, 1 byte(s) differ, transient)) |
| 🟢 | FCEUX 2.0.0 | 3212S | 3212S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.0.2 | 1330M, 2362S | 1330M : S (3001 frames, screen 0.12% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 2362S : S (3001 frames, screen 0.12% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.1.0 | 2355S | 2355S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.1.0a | 2330S, 2344S | 2330S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 2344S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.1.1 | 1331M, 2361S | 1331M : S (3001 frames, screen 0.13% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 2361S : S (3001 frames, screen 0.13% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.1.2 | 2753S, 5426S | 2753S : S (3001 frames, screen 0.22% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 5426S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; diverged (frame 34, domain wram, byte 0x6fd, 0x00 / 0x10, 2 byte(s) differ, transient; fir) |
| 🟢 | FCEUX 2.1.3 | 3055S, 3100S | 3055S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 3100S : S (1001 frames, screen 0.45% mean, 0/1001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.1.4a | 1962M, 3078S | 1962M : S (3001 frames, screen 0.13% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 3078S : S (3001 frames, screen 0.13% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.1.5 | 3298S, 3382S | 3298S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; diverged (frame 302, domain wram, byte 0x6fd, 0x00 / 0x01, 2 byte(s) differ, sustained)); 3382S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.2.0 | 4383S | 4383S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.2.0.2776 | 5146S | 5146S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.2.1 | 2676M, 2977M | 2676M : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 2977M : S (3001 frames, screen 0.25% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.2.2 | 4444M, 4634S | 4444M : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 4634S : S (401 frames, screen 1.07% mean, 0/401 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.2.3 | 1332M, 1349M | 1332M : S (3001 frames, screen 0.12% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 1349M : S (3001 frames, screen 0.13% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.3.0 | 7110S | 7110S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.3.3 | 5659S | 5659S : S (3001 frames, screen 0.25% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.4.0 | 7305S | 7305S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.6.4 | 10180S, 6555M | 10180S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 6555M : S (3001 frames, screen 0.13% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.6.5 | 8055S, 8588S | 8055S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 8588S : S (3001 frames, screen 0.25% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.6.6 | 10708S, 6785M | 10708S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal); 6785M : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.6.6 New PPU | 10514S | 10514S : S (3001 frames, screen 0.24% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |
| 🟢 | FCEUX 2.8.0 | 10859S | 10859S : S (3001 frames, screen 0.23% mean, 0/3001 frames over 5%, longest run 0; RAM equal) |

## PCE

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 2.3.1 | 4039M, 6490S | 4039M : diverge trame 15 (13 o., sustained); 6490S : diverge trame 15 (13 o., sustained) |
| 🔴 | BizHawk 2.4 | 4191M | 4191M : diverge trame 15 (13 o., sustained) |
| 🔴 | BizHawk 2.4.0 | 6736S | 6736S : diverge trame 15 (13 o., sustained) |

## SMS

| | Émulateur (révision) | Films rejoués | Détail |
|---|---|---|---|
| 🔴 | BizHawk 1.11.4 | 3292M, 5323S | 3292M : écran sustained, 3000 frames, screen 12.18% mean, 1997/3000 frames over 5%, longest run 625; diverged (frame 2, domain wram, byte 0x10, 0x00 / 0x36, 27 byte(s) differ, transient; firs; 5323S : écran sustained, 3000 frames, screen 12.18% mean, 1997/3000 frames over 5%, longest run 625; diverged (frame 2, domain wram, byte 0x10, 0x00 / 0x36, 27 byte(s) differ, transient; firs |
| 🔴 | BizHawk 1.11.6 | 3154M, 5136S, 3156M | 3154M : écran sustained, 3000 frames, screen 36.31% mean, 2843/3000 frames over 5%, longest run 1057; diverged (frame 1, domain wram, byte 0x1ffe, 0x00 / 0x01, 1 byte(s) differ, transient; fir; 5136S : écran sustained, 3000 frames, screen 36.31% mean, 2843/3000 frames over 5%, longest run 1057; diverged (frame 1, domain wram, byte 0x1ffe, 0x00 / 0x01, 1 byte(s) differ, transient; fir; 3156M : écran sustained, 3000 frames, screen 25.19% mean, 2757/3000 frames over 5%, longest run 1062; diverged (frame 3, domain wram, byte 0x1000, 0x00 / 0xe0, 175 byte(s) differ, sustained |
| 🔴 | BizHawk 2.3 | 3816M | 3816M : écran sustained, 3000 frames, screen 21.42% mean, 2435/3000 frames over 5%, longest run 1044; diverged (frame 3, domain wram, byte 0x1000, 0x00 / 0xe0, 175 byte(s) differ, sustained |
| 🔴 | BizHawk 2.3.0 | 6130S | 6130S : écran sustained, 3000 frames, screen 21.42% mean, 2435/3000 frames over 5%, longest run 1044; diverged (frame 3, domain wram, byte 0x1000, 0x00 / 0xe0, 175 byte(s) differ, sustained |
| 🔴 | BizHawk 2.3.1 | 3904M, 6255S | 3904M : écran sustained, 3000 frames, screen 19.64% mean, 2163/3000 frames over 5%, longest run 1062; diverged (frame 3, domain wram, byte 0x1000, 0x00 / 0xe0, 175 byte(s) differ, sustained; 6255S : écran sustained, 3000 frames, screen 19.64% mean, 2163/3000 frames over 5%, longest run 1062; diverged (frame 3, domain wram, byte 0x1000, 0x00 / 0xe0, 175 byte(s) differ, sustained |
| 🔴 | BizHawk 2.4.0 | 6621S | 6621S : écran sustained, 1000 frames, screen 4.42% mean, 64/1000 frames over 5%, longest run 63; diverged (frame 3, domain wram, byte 0x1000, 0x00 / 0xe0, 175 byte(s) differ, sustained |
| 🟠 | Dega 1.13 | 2752S | non testable : desync run: unsupported movie timeline: Alex Kidd in Miracle World.mmv |
| 🟠 | Dega 1.15 | 2309S | non testable : desync run: unsupported movie timeline: Mickey_Mouse_-_Castle_of_Illusion_(UE)_[!]. |
| 🟠 | Dega 1.16 | 1452M, 2546S | non testable : desync run: unsupported movie timeline: sonikkustar,angerfist-alexkiddmiracle.mmv |
| 🟠 | Dega 1.16 MAME core | 1344M | non testable : desync run: unsupported movie timeline: angerfist,wwmarx-smscastleofillusion.mmv |
| 🟠 | Dega 1.16, MAME core | 2369S, 1583M, 2766S, 2396S | non testable : desync run: unsupported movie timeline: Castle of Illusion Starring Mickey Mouse (U |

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
