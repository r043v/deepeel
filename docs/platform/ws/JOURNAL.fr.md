# WonderSwan : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 30 décembre 2026 — `80`–`83`, `69` et `6B` étaient « illégales » pour l’analyse

Le décodeur V30MZ de deepeel prévoyait la taille de leurs immédiats mais les avait oubliées dans la liste des
instructions à ModRM : elles sortaient « illégales », longues d’un octet, depuis l’arrivée de la WonderSwan. Les
octets de leurs opérandes n’étaient pas comptés comme du code. Trouvé par `v30mz_decoders` (nouveau CTest) : quatre
millions de suites d’octets, décodeur d’analyse contre décodeur de m0boy, préfixes additionnés ; aucun écart de
longueur ni de destination sur les instructions que les deux acceptent. Les couvertures WS antérieures sont à
refaire pour compter ces octets.

## WonderSwan recompilé

- `deepeel ROM.ws` construit maintenant le jeu : projet C (runtime V30MZ interprété, ROM embarquée, lecteur SDL2) compilé par le pilote direct, sans CMake ni Ninja. Le code natif V30MZ n'est pas encore émis (l'interpréteur exécute tout) ; la couverture est acceptée mais pas encore exploitée. Essai : ROM de bench, 300 trames, build en 18 s.

## 0.573.0 : `deepeel.exe` télécharge sa chaîne de compilation

- Sous Windows, sans compilateur C détecté (ni `M0BOY_CC`, ni `toolchain/` à côté de l'exe, ni PATH), le programme
  télécharge une fois une chaîne GCC 16.2.0 réduite (WinLibs UCRT, 87 Mo, avec les fichiers de développement SDL2)
  depuis la release `toolchain-win64`, vérifie son sha256 (`certutil`), l'extrait avec `tar` dans
  `%LOCALAPPDATA%\m0boy\toolchain-<empreinte>` et la réutilise ensuite. `M0BOY_NO_DOWNLOAD=1` l'interdit ; en cas d'échec le
  message donne l'URL à poser à la main. Utilise `curl.exe`, `certutil` et `tar` fournis par Windows 10/11.
- Correctif Windows : les sorties capturées d'un processus fils perdent leurs `\r` (le nom de système lu dans `--info`
  arrivait avec un retour chariot, d'où « unknown --system »).
- Vérifié sous Wine : ROM WonderSwan -> `deepeel.exe scout-build` -> `.exe` produit et lancé, avec la chaîne en cache.
  Le téléchargement lui-même (`curl.exe`, `certutil`) n'a pas pu être exercé sous Wine : à confirmer sur un vrai Windows.
- Build Windows : LTO, pas de PGO (aucune exécution instrumentée sous Windows ici).

## 2026-12-27 : un appel direct reste dans sa région

- Un `CALL` proche à cible connue coupait la région au retour et repassait par le répartiteur. Le site de
  retour reste maintenant dans la région et l'appel saute à sa cible quand elle y est aussi ; `RET` reste
  dynamique.
- `bench_ws` : 134,22 instructions hôte par instruction invitée avant, 100,85 après (287,24 pour
  l'interpréteur) ; mêmes empreintes qu'avec `--interp`.
- Reste : chaque sortie de région coûte la garde, la recherche d'entrée, le calcul de l'échéance et la
  sauvegarde de tous les registres.

## 27/12/2026 — WonderSwan : corrections de la contre-vérification de l'audit

Détail et verdicts : [wonderswan-conformite](../../audits/wonderswan-conformite.fr.md). Visibles dans les rapports :
les fourches prennent bien l'autre issue (`set_pc` rendait une autre adresse, `LE/G` et `BE/A` ne s'inversaient pas
toujours), `FL` porte ses 16 bits, et les films lisent les colonnes `X2 X4 Y2 Y4`. Les couvertures WonderSwan
antérieures ne sont plus directement comparables.

## 2026-12-28 : preuve de recompilation, étape 1

- `tests/ws_recomp_proof.py` : une même couverture deepeel pour l'interpréteur, le natif fidèle et le portage, mono et
  couleur, comparés par `deepeel desync`. Natif fidèle identique à l'interpréteur ; portage identique en image et en
  événements, mais pas en son (critère ouvert, le test sort en 77).
- Défauts trouvés et corrigés dans m0boy : saut d'attente après une interruption, `state_hash` dépendant de la pile.
- Nouvelle sous-commande `deepeel desync syncpoints` (natif par blocs contre interpréteur instruction par instruction).
- Détails : [plan de recompilation](../RECOMPILATION-WS-DOS.fr.md).


## 2026-12-28 : son du portage et écritures lues par le son

- `--ws-port` compte les cycles comme le fidèle et ne garde que les accès directs aux ports constants ; `ws_recomp_proof`
  passe (identique à l'interpréteur sur tous les domaines). `bench_ws_port` 75,78 -> 47,32.
- Corrigé aussi dans le fidèle : table d'onde ou tampon de DMA sonore réécrit en cours de région (trouvé par la fixture
  étendue, `desync`, bloc son trame 5). `bench_ws` 44,50 -> 47,32.
- Détails : [plan de recompilation](../RECOMPILATION-WS-DOS.fr.md).

## 2026-12-28 : natif WS en campagne (éclaireur)

- La campagne construit le jeu WS et le fait jouer depuis les instantanés de l'exploration ; le code interprété et des
  états reviennent à deepeel. CTest `ws_scout`.
- `--load-state` du jeu construit accepte un instantané deepeel d'une cartouche à SRAM.
- Détails : [plan de recompilation](../RECOMPILATION-WS-DOS.fr.md).

## 2026-12-28 : portage cadencé par les IRQ du jeu

- `--ws-port` ne compte plus les cycles (attentes, IRQ à la ligne, `REP MOVS`/`STOS` en boucles C) ; `bench_ws_port`
  47,32 -> 26,44. Le son n'est plus identique à l'octet : jugé par `deepeel desync audible`, nouvelle commande.
- Détails et tolérance : [plan de recompilation](../RECOMPILATION-WS-DOS.fr.md).


## 2027-01-02 : EEPROM et horloge (audit 10-11)

Vérifié contre `stsws`, corrigé dans m0boy (`targets/wonderswan/runtime`, partagé par le pont et les portages) :

- le bit `Done` de l'EEPROM de cartouche retombe à l'écriture et à l'effacement ;
- hors mode couleur, l'EEPROM interne d'une machine couleur répond comme celle du mono (128 octets, 6 bits) ;
- l'horloge relit `AM/PM` aussi en mode 24 h, remplace un champ BCD invalide par sa valeur par défaut et avance au
  1er du mois suivant pour un jour que le mois n'a pas ;
- le registre d'alarme est en écriture seule (une lecture rend `FF FF` et l'y inscrit) et l'alarme compare les bits
  bruts ;
- la fréquence sélectionnée était d'une octave trop basse ; le calcul n'utilise plus de division ;
- `ws_pc` recharge et sauvegarde l'EEPROM de cartouche, et l'EEPROM interne (`.ieeprom`) quand un jeu l'a écrite.

Reste : les ports impairs `$BB`/`$BD` en bus ouvert sur mono, car la largeur d'un accès n'arrive pas au bus.

## 2 janvier 2027 — film TASVideos 3199M synchrone (BizHawk 1.11.6)

- Le chargeur ignorait `Rotate` et la deuxième manette (celle que le jeu lit quand la console est tenue à la verticale).
- Les versions de BizHawk avant 2.5 ont un autre cœur vidéo Cygne : le timer VBlank avance au retour à la ligne 0, une
  écriture du port `$A2` recharge un timer au front d'activation, le nombre de lignes ne change pas (port `$16` sans
  effet). m0boy le reproduit avec `bizhawk_legacy` ; deepeel le choisit par le profil de compatibilité
  (`DP_WS_LEGACY_CYGNE=1`, `DP_WS_EDGE_LINES=0`), intégré au binaire. `emu=BizHawk 2.1` capturait aussi `2.10` : les
  versions 2.10 et 2.11 ont leur propre bloc.
- Référence produite par `desync cygne-reference` depuis les sources 1.11.6 (voir [DESYNC.fr.md](../../DESYNC.fr.md)).
- Écarts de temps restants, trouvés un à un avec `desync first --loops --drift` et corrigés dans m0boy (révision
  683575c7, sous `bizhawk_timing`) : entrée d'interruption à 32 cycles ; pas d'ombre d'interruption ; port `$18` sans
  effet sur la ligne ; coûts de `CMP mem,imm8`, `XCHG`, `IRET`, `RETF imm` et `NOT`/`NEG` ; le prologue d'un `REP`
  est compté sur la tranche choisie avant lui ; les lignes de touches sont mémorisées à l'écriture du port `$B5`.
- La trace de référence compte le dépassement de la tranche précédente dans l'horodatage du début de trame (le cœur
  remet son compteur à zéro à chaque trame).
- L'image enregistrée par deepeel est désormais dessinée ligne par ligne pendant la trame, comme le cœur de référence.
