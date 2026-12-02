# Compatibilité des émulateurs d'enregistrement : état de la synchro deepeel et m0boy

État au 2026-12-02. Toutes les valeurs sont des **observations de l'outil** (machine concrète, RAM à zéro), jamais des
mesures de matériel. Le nom d'émulateur est celui de l'API TASVideos (`deepeel tasdb emu`), jamais l'en-tête du film.
Complète [EMULATEURS.fr.md](EMULATEURS.fr.md) (liste des révisions suivies) et [DESYNC.fr.md](DESYNC.fr.md) (méthode).

Légende. **S** = synchro établie sur toute la durée testée ; **P** = partielle (rupture connue) ; **D** = désynchronisé ;
**?** = jamais mesuré ici ; **off** = film désactivé dans la campagne. « Oracle » = ce qui sert de référence pour
`deepeel desync` (rejeu réel de l'émulateur, trace de bus/instructions ou RAM par trame).

## Profils de compatibilité (mécanisme générique)

Un enregistreur qui ne tourne pas comme le matériel (horloge, ordre des événements, latence d'entrée) est traité par
**un profil** : un bloc texte (`profiles/compat/*.compat`, ou le défaut de `src/core/emuprofile.c` ; plateforme, préfixe du nom d'émulateur, réglages d'environnement
du noyau). La campagne (`deepeel auto`) et `deepeel desync run` lisent la même table ; ajouter un enregistreur =
ajouter une ligne, sans toucher au noyau ni aux outils. Un réglage marqué *replay seul* est ignoré quand une capture
DSY2 alignée est demandée (le décalage d'entrée y est interdit).

| Plateforme | Préfixe | Réglages appliqués | Effet mesuré |
|---|---|---|---|
| md | `Gens` | `DP_MD_GENS=1` (lignes de 488 cycles, temps Starscream, DMA et verrou d'entrée Gens), `DP_TAS_PAD_SHIFT=1` (replay seul) | Sonic 1, film 8563S (Gens 11b), 3000 trames contre Gens-rr 11c : sans profil (campagne : 100 % de stagnation), X du joueur diverge dès la trame ~1000 (9467 contre 9469, puis 8500 contre 9466 à 2000) ; avec profil, écart ≤ 6 px à 2990 (9449 contre 9455), même zone/acte |
| gbc | `BizHawk 2.3.2` | `DEEPEEL_TAS_RTCOFF` lu dans le film | Crystal : registres alignés sur Gambatte jusqu'à la trame 9 982 |
| snes | lsnes / Snes9x | `DEEPEEL_TAS_SNES_COMPAT`, frontière de trame propre au pilote | voir DESYNC.fr.md (SmashManiac, Gaia) |

## Tableau par émulateur

| Plateforme | Émulateur (révision) | Format | Oracle disponible | deepeel | m0boy | Notes |
|---|---|---|---|---|---|---|
| GB/GBC | BizHawk 2.3 / 2.3.0 (Gambatte) | BK2 | Gambatte natif (`gambatte-reference`), BizHawk | S | S | Zelda DX V1.0 : fin du jeu (4017M, 4084M) |
| GBC | BizHawk 2.3.2 (Gambatte) | BK2 | idem + `--bizhawk-232` | P | P | Crystal : alignée à la trame 9 982, piste STAT mode 0 |
| GBC | BizHawk 2.4.1, 2.9.1 | BK2 | BizHawk | ? | ? | films sur ROM japonaise |
| GB | BizHawk 2.0 (cœur GBHawk, boot ROM DMG) | BK2 | **BizHawk 2.11.1 réel**, cœur GBHawk (`bizhawk_dsy.exe gbhawk`, boot ROM par `BIZHAWK_GB_BIOS`, défaut `~/dev/m0boy/roms/gb/[BIOS]…`) | OK | P | Super Mario Land 2 3746M : m0boy retire volontairement les 334 trames de boot ROM du film (`DP_TAS_GAMBATTE_DMG_BOOT_FRAMES`), donc m0boy[f] se compare à BizHawk[f+333] ; WRAM, trames 3 à 2 300 : 20 trames différentes sur 2 297 (8 d'écart notable autour de la trame 520 = début du remplissage du « game end glitch », 12 de 1–2 octets), le reste identique. Cœur 2.11.1, pas 2.0 |
| GB | BizHawk 2.3.1 (Gambatte, boot ROM DMG) | BK2 | **BizHawk 2.11.1 réel**, Gambatte avec boot ROM (`bizhawk_dsy.exe gbbios`, `BIZHAWK_GB_BIOS`) | P | P | Super Mario Land 2 4042M (74 651 trames), WRAM, m0boy[f] = BizHawk[f+334] (334 trames de boot ROM retirées par deepeel) : trames 5 à 2 313 identiques hormis l'octet `$0C18` (écart constant de 6, 920 trames) ; divergence franche à la trame 2 314 (290 octets, puis 5 898 stables) : m0boy exécute le code de la WRAM remplie de `0x61` (glitch d'exécution arbitraire) là où BizHawk ne le fait pas, c'est un comportement dépendant du cycle exact (DIV, entrées, phase de trame), à instruire avec une trace d'instructions de l'oracle. Mesuré : la WRAM de l'oracle reste figée de la trame 2 300 à 2 399 au moins (le glissement sur `0x61` ne finit pas), alors que m0boy en sort à 2 313 (290 octets changent, puis 1 093) ; le cycle où le glissement atteint la zone I/O ou une interruption diffère Cœur 2.11.1, pas 2.3.1 |
| GB | BizHawk 2.9.1 (Gambatte) | BK2 | **BizHawk 2.11.1 réel** (cœur Gambatte, `tools/bizhawk_dsy` : `mono bizhawk_dsy.exe gb ROM masks.bin out.dsy N`, `LD_LIBRARY_PATH=~/dev/BizHawk/output/dll`, masques par `deepeel desync masks`) ; le cœur libretro Gambatte n'est pas un oracle valable (autre définition de la trame) | OK | P | Super Mario Land 6596M, 5 000 trames, WRAM : m0boy[f] = BizHawk[f-1] (étiquetage du pilote : trame n du pilote = état après n+1 trames) ; trames 3 à 5 000 : 146 différentes sur 4 998, dont 140 d'un seul octet (`$C0DB`, décalage d'une unité d'un compteur, à partir de la trame 670, juste après le saut de 2 trames du compteur LCD éteint) et la trame 16 (`$CFFD`) ; trame 2 : 1 660 octets (démarrage). Cœur 2.11.1, pas 2.9.1 : à reconfirmer sur la révision d'enregistrement ; NB : mon essai précédent face au cœur libretro (divergence trame 2) était un artefact d'oracle |
| GB/GBC | VBA-rr (v22, v23.6 svn480) | VBM | VBA-rr (désactivé) | off | off | désynchro sur Zelda DX ; 2076M tient sur DMG |
| MD | Gens-rr 11b / 11c, 9f, 9z | GMV | Gens-rr sous wine (`tools/gens_dsy.lua` : WRAM 64 Kio + registres par trame), BizHawk GPGX | S avec profil `Gens` : campagne Sonic 1 du 2026-12-02, 4 films rejoués jusqu'au bout sans stagnation (2342S 7 986 trames, 370S 9 611, 8563S 5 179, 1843S 60 644) ; Gens 11b et 11c identiques sur 8563S (RAM, 3000 trames) | S | rupture connue (mesures antérieures au profil, à refaire) 1843S trame 37 318 ; SoR 1845S après V-int 20 407 |
| MD | BizHawk GPGX | BK2 | BizHawk (hook écriture/CPU) | ? | ? | ROM REV01 du film 7988S manquante |
| NES | FCEUX 2.2.2 | FM2 | FCEUX (non fourni ici) | stagnation | stagnation | Super Mario Bros. (World), 7675S (453 999 trames) : arrêt à la trame 44 391 sans nouvel octet ROM depuis 1 191 trames ; la stagnation est un critère de couverture, pas une preuve de desynchro (aucun oracle FCEUX sur ce poste ; contre le cœur libretro Nestopia, `desync run --reference nestopia_libretro.so`, 6000 trames : alignés (à ±2 trames près) jusqu'à ~1100, puis m0boy a une trame de retard sur le saut (X 50 contre 51 à la trame 1170) et reste figé à X=68 contre 81 à la trame 1200, alors que Nestopia continue (décalages d'entrée ±1 testés : sans effet) : divergence réelle côté m0boy ou différence FCEUX/Nestopia, non tranchée ; `DP_NES_RAM_FILL=0xFF` (motif d'allumage FCEUX, nouveau réglage) sans effet sur ce film) **Oracle FCEUX 2.8.1 (compilé, Lua `tools/fceux_dsy.lua`, comparé par `tools/dsy1_cmp.py`, RAM d'allumage `DP_NES_RAM_FILL=00000000FFFFFFFF`, motif FCEUX 2.6+)** : 3000 trames de 7675S : position X de Mario alignée à ±1 pixel jusqu'à la trame ~700, puis m0boy reste figé à X≈50 alors que FCEUX avance (X 52 à la trame 725, 82 à 761) : divergence réelle de m0boy (collision/ordre des sprites ?), pas un artefact Nestopia ; l'écart de 1 pixel sur trames impaires vient de la sous-position ; (FCEUX 2.8.1 et non 2.2.2 : rejeu approximatif de ce film) ; analyse plus fine (réglages `DP_TAS_PAD_SHIFT=1` et `DP_NES_WARMUP=N`, nouveau, phase de démarrage ; N=0/1 + décalage 1 équivalent à N=2 + décalage 2) : les registres pad sont identiques trame à trame, mais `$077F` (compteur d'intervalle) est décalé de 1 depuis le démarrage, la vitesse de Mario accélère avec une trame de retard (`$57` : 0,0,1,2 côté FCEUX contre 0,0,1,1,2 côté m0boy, trames 195-199) et la sous-position diffère d'un demi-pixel ; à la trame 393 ce demi-pixel fait atterrir Mario sur une plateforme (y=144) que FCEUX franchit (y=176) : écart de cadencement intra-trame du noyau NES (instant du NMI), non encore localisé, aucun réglage d'environnement ne l'absorbe (première divergence inexpliquée : trame 393 au mieux) ; 59 films écartés : autre version de la ROM (SHA1 41cf3276…) |
| NES | BizHawk NesHawk | BK2 | BizHawk | P | P | pause 2026-11-25 : désynchros films NES |
| PCE | BizHawk PCEHawk | BK2 | BizHawk | P | P | Bonk III 4039M : 68 420 trames sans divergence soutenue |
| PCE | BizHawk 2.8 TurboNyma | BK2 | aucun émulateur actuel ne le rejoue | D | D | Shinobi (J) |
| SNES | lsnes rr2-β23 (bsnes v085) | LSMV | lsnes natif ou sous wine | P | P | Gaia 4540M/6212M : piste DRAM `dma_counter` |
| SNES | Snes9x 1.43 / 1.43 v9 (rr) | SMV | Snes9x capture | P | P | 859M : écarts A-RAM $F3/$F4-F7 (artefact de capture) |
| SNES | BizHawk 2.5.2 (Libsnes) | BK2 | BizHawk | P | P | profil `bsnes-v087-randomized` |
| GG | BizHawk 2.0.1 (cœur GPGX) | BK2 | cœur libretro Genesis Plus GX (`--reference …/genesis_plus_gx_libretro.so`) | P | P | Sonic the Hedgehog GG 3483M, 3000 trames : avec le profil `bizhawk-gg.compat` (`GG_FRAME_PHASE=15960`, frontière de trame 70 lignes avant la ligne 0, trouvée en comparant les PC d'interruption de GPGX à ceux de m0boy) la première divergence passe de la trame 3 (100 % des trames, 25 octets d'écart) à la trame 7, un seul octet de pile, 832 trames sur 3 000 avec ≤ 23 octets d'écart (résidu : PC empilé par l'IRQ, grain du cycle Z80) ; sans profil : désynchronisé dès la trame 3 |
| NGP | BizHawk 2.2 NeoPop | BK2 | BizHawk | bloqué | bloqué | Metal Slug 2nd Mission 3781M/6081S : la ROM locale (SHA1 71e1f9bf…) n'est pas le dump référencé par TASVideos, `tasmeta` ne résout donc pas le film (règle : API obligatoire) ; il faut le dump `[!]` |
| SMS | BizHawk 1.11.6 (SMSHawk) | BK2 | BizHawk courant, cœur libretro Genesis Plus GX (`--reference …/genesis_plus_gx_libretro.so`) | D | D | Alex Kidd in Miracle World 5136S (3154M), ROMs U V1.0 et UE V1.1, 3000 trames : RAM identique jusqu'à la trame ~64 puis m0boy a une trame de retard (table de sprites vidée à la trame 67 contre 65/66 chez la référence) et diverge durablement dès la trame 86, avant la première entrée (trame 88) ; les deux oracles (BizHawk courant et GPGX) donnent le même résultat : écart de m0boy (phase de trame au démarrage), non encore corrigé ; `DP_TAS_PAD_SHIFT` sans effet sur SMS ; second film, Sonic the Hedgehog SMS 3156M (BizHawk 1.11.6), 2000 trames : m0boy a exactement une trame de retard dès la trame 2 (table de sprites écrite à la trame 3 contre 2) puis ne reproduit jamais la table de sprites de l'écran-titre de la référence (trame 27+) : le retard est donc systématique au démarrage, pas propre à Alex Kidd ; forcer les profils SMSHawk 0/1/2 du backend (variable temporaire, retirée) : aucun effet ; la cause est la phase de la frontière de trame, résolue pour le cœur GPGX (voir la ligne GG) : Sonic SMS 3156M face à GPGX avec `GG_FRAME_PHASE=15960` ne diverge qu'à la trame 26, 215 trames sur 1 900 avec écart ; face à BizHawk 1.11.6 aucune phase n'aligne (SMSHawk 1.11.6 diffère de GPGX dès la trame 2), Alex Kidd inchangé (trame 58) |

« ? » : aucun film de cette plateforme n'a été rejoué sur ce poste face à son oracle. Les ROMs de toutes les
plateformes de `~/dev/m0boy/roms` servent aux tests de rejeu ; les films, eux, viennent de TASVideos (récupérés par
`deepeel auto` / `tasdb`).

Les anciennes versions de Gens-rr (9.5b à 11svn) sont extraites de `GensRerecording_old_versions.7z` et tournent sous wine avec `tools/gens_dsy.lua` : elles servent d'oracle à la version exacte d'enregistrement.

## Comment ajouter un émulateur

1. Résoudre le nom via `deepeel tasdb emu ROM TRAMES`.
2. Si le rejeu diverge : produire la référence (rejeu réel de l'émulateur, `desync run`), localiser la première
   divergence (`desync first --unit write --addr-range … --final-words`).
3. Reporter la cause sous forme de réglages noyau, puis les déclarer dans un fichier `profiles/compat/NOM.compat` (blocs `platform=`, `emu=`, `note=`, `CLE=VALEUR`, suffixe ` replay` pour un réglage ignoré en capture alignée) : chargé à l'exécution depuis `$DEEPEEL_COMPAT_DIR` (défaut `./profiles/compat`), sans recompiler ; le bloc le plus tardif l'emporte. Le profil intégré par défaut est dans `src/core/emuprofile.c`.
4. Mettre à jour ce tableau dans le même commit.
