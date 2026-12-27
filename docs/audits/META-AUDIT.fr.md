# Méta-audit : les audits de fidélité, leurs contre-vérifications et leurs corrections

Vérification indépendante du 27/12/2026. Objet : les douze rapports de ce dossier (DeepSeek), les fiches
`*-conformite.fr.md`, la contre-vérification Saturn et les corrections de m0boy et de ce dépôt depuis le 27/12
(m0boy jusqu'à `72b08e64`). Lecture du code, des documents et des différences de commit : **rien n'a été exécuté ni
compilé**, aucun code modifié. Les corrections WonderSwan, NGP, Vectrex, M0+, DOS et Saturn en cours ne sont pas
jugées. Les fichiers `refs/` cités sont ceux du dossier de travail des audits, hors du dépôt.

## En bref

- Les constats de code des audits sont fiables : sur 78 écarts tirés que la lecture permet de trancher, 72 sont
  justes, 5 justes en partie, 1 faux. 30 autres n'ont pas été tranchés ici.
- Leurs références le sont moins : **deux documents cités n'ont jamais été obtenus**, et l'écart faux s'appuie sur
  l'un d'eux.
- Une **réfutation Saturn est fausse** (registre HCNT) et un test existant fige la valeur du code.
- Aucune correction lue ne contredit sa référence, mais **des corrections de l'interpréteur n'ont pas atteint les
  émetteurs** : le natif PC Engine diverge de l'interpréteur.
- Le principal trou de couverture : **les traducteurs statiques, qui sont le produit, n'ont presque pas été audités**.

## 1. Exactitude des audits

Tirage : `random.Random("meta-2026-12-27-<nom>")` (Python), `<nom>` parmi `nes snes gameboy megadrive pcengine sms
neogeo ngp wonderswan vectrex m0plus dos`. Dans la section « écarts classés » : jusqu'à 4 écarts d'impact élevé, puis
complément à 9 parmi les autres. Code jugé : la copie que l'audit a lue. « Non tranché » : ni la lecture du code ni
les documents présents ne suffisaient dans cette passe (exécution, mesure, ou vérification non faite) ; ce n'est pas
« invérifiable » en soi.

| Audit | Numéros tirés | Justes | En partie | Faux | Non tranchés |
|---|---|---:|---:|---:|---:|
| NES | 1 3 4 6 7 28 34 40 44 | 8 | 0 | 0 | 1 (44) |
| SNES | 1 2 4 8 12 22 25 29 30 | 7 | 0 | 0 | 2 (22, 29) |
| Game Boy | 1 2 3 6 9 14 17 19 22 | 6 | 0 | 0 | 3 (3, 19, 22) |
| Mega Drive | 1 2 3 5 17 21 23 24 27 | 5 | 0 | **1 (23)** | 3 (21, 24, 27) |
| PC Engine | 1 2 3 4 9 12 18 21 28 | 6 | 2 (2, 4) | 0 | 1 (9) |
| SMS/GG/SG/MSX | 1 2 5 7 8 10 11 14 18 | 6 | 1 (7) | 0 | 2 (14, 18) |
| Neo Geo | 1 2 3 6 9 12 14 15 19 | 7 | 0 | 0 | 2 (9, 12) |
| NGP | 3 4 5 7 10 11 19 22 24 | 5 | 1 (5) | 0 | 3 (10, 22, 24) |
| WonderSwan | 1 2 7 10 12 14 15 17 21 | 5 | 1 (7) | 0 | 3 (15, 17, 21) |
| Vectrex | 1 2 8 10 12 19 20 23 25 | 5 | 0 | 0 | 4 (12, 20, 23, 25) |
| Cortex-M0+ | 1 2 3 4 6 8 11 14 17 | 7 | 0 | 0 | 2 (8, 17) |
| DOS | 4 6 9 10 22 27 30 41 43 | 5 | 0 | 0 | 4 (22, 27, 41, 43) |
| **Total** | 108 | **72** | **5** | **1** | **30** |

Aucun des écarts d'impact élevé tirés n'est faux.

Erreurs trouvées :

- **Mega Drive 23** (PSG, « le latch `$E0` ne doit pas réinitialiser le LFSR ») : faux. Maxim
  (`SN76489-20030421.txt`, § bruit) dit que toute écriture du registre de bruit réinitialise le registre à décalage.
  Le code est juste (`md_full_audio.c:40`). Le même rapport classait d'ailleurs la ligne voisine « conforme ». Écart
  de faible impact : la contre-vérification ne l'a pas regardé, un agent pourrait le « corriger ».
- **PC Engine 2 et 4** : en partie (déjà dit par la contre-vérification, confirmé).
- **SMS 7** (bruit bipolaire) : le code sort bien ±amp, mais cela revient au doublement que Maxim propose ; la
  réfutation est juste.
- **NGP 5** : le défaut existe, mais `SYSFONTSET` écrit 768 tuiles (`$A000-$CFFF`), pas 512.
- **WonderSwan 1** (temps `NOP`, `Jcc`) : conforme à `v30mz_hw.txt`, mais le rapport omet que le code dit avoir mesuré
  `Jcc` sur BizHawk. Appliquer la correction proposée sans profil de film casserait la synchronisation TAS. Même
  angle mort ailleurs : les audits distinguent mal le cœur matériel et les profils de compatibilité.
- **Neo Geo 19** : constat juste (`neogeo_bios_boot.h`, 354 809 lignes d'états figés issus de vrais BIOS et de
  cartouches, dans un dépôt public), mais classé **faible** et non repris. C'est une question de droits : à trancher
  par le propriétaire.

### Documents et citations

- **`refs/megadrive/SN76489AN_TI_datasheet.pdf` n'existe pas.** Le téléchargement a répondu 403 (`run-md.log`) ; le
  rapport le liste comme présent et lui fait dire ce qui fonde l'écart 23. La fiche TI disponible côté SMS est un
  scan sans couche texte.
- **`devwiki_03_Graphics_DMA.txt` n'existe pas** (audit NGP, § micro-DMA). L'agent a lancé un `grep` sur ce nom avec
  les erreurs masquées, n'a rien obtenu, puis l'a cité avec un contenu.
- Les citations anglaises longues (contrôle automatique sur les textes de `refs/`, puis à la main pour les absentes)
  se retrouvent, à des coupes et paraphrases près. Aucune citation inventée trouvée. Les références par numéro de page
  des PDF n'ont pas été contrôlées une à une.
- La mention « d'après mes connaissances, non vérifié » est très rare (0 à 9 par rapport) au regard des affirmations
  sans document.
- Des sources d'émulateurs (MAME, ymfm) ont été téléchargées et servent de référence (Neo Geo, NGP), alors que le
  protocole demande la documentation du matériel.

## 2. Couverture

Transversal, par ordre de gravité :

1. **Traducteurs statiques** (`recompiler/src`) : à peu près pas audités. Le rapport PC Engine le dit ; ceux de NGP,
   M0+, SMS ne mentionnent aucun émetteur, ceux de Mega Drive et Neo Geo presque pas. Le traducteur Z80 commun
   (SMS, GG, SG-1000, MSX, Mega Drive, Neo Geo, NGP) et le traducteur 6502 commun ne sont le poste d'aucun audit.
   C'est là que la section 4 trouve des divergences.
2. **Aucune suite de conformité CPU** (vecteurs par instruction, zexall, ROM de test) : le protocole interdit
   l'exécution, les CPU n'ont été relus que par familles.
3. **Sauvegardes d'état, hôtes, régions PAL** : survolés ou renvoyés à « non couvert ».
4. **PICO-8** n'est dans aucune file. GBA et GP32 sont confiés ailleurs.

Par cœur (postes importants absents ou seulement effleurés) :

| Cœur | Manque principal |
|---|---|
| NES | audio d'extension, mappers au-delà d'UxROM, traducteur |
| SNES | S-DSP au bit près, SPC700 cycle à cycle, coprocesseurs, émetteur 65816 |
| Game Boy | APU (triggers, wave RAM), chemins ARM en assembleur, émetteur SM83 |
| Mega Drive | émetteur 68000, Z80 opcode par opcode, sauvegardes et mappers |
| PC Engine | CD-ROM² et ADPCM, SuperGrafx, émetteur |
| SMS/MSX | YM2413, drapeaux Z80 sur vecteurs, traducteur Z80 |
| Neo Geo | 68000 et Z80 par opcode, YM2610 au niveau du signal |
| NGP | jeu d'instructions TLCS-900H rare, décodeur statique, traducteur |
| WonderSwan | UART, temps du bus et du préfetch |
| Vectrex | partie analogique, `via_asm.S`, émetteur 6809 en entier |
| M0+ | périphériques LPC/SAMD non utilisés, traducteur |
| DOS | spécification LE, PIT, son, instructions 486 |

## 3. Contre-vérifications

**Consoles.** Les réfutations et « en partie » contrôlées tiennent : Game Boy 3 (bloc HDMA retardé, non perdu), SMS 7,
SNES 1 et 3, PC Engine 2, 3 (bits de `$1402`) et 4 (TSB non tranché). Deux faiblesses :

- seuls les impacts élevés et moyens sont revus : l'erreur Mega Drive 23 passe au travers ;
- beaucoup de « confirmé par lecture » relisent le code sans relire la référence : ils confirment le constat, pas la
  norme.

**Saturn** (33 réfutés sur environ 260 verdicts, 8 tirés avec la graine `meta-2026-12-27-saturn-refutes`) : 6 tiennent
ou sont plausibles, 1 est mal étiqueté (SMPC-05a : « réfuté » pour une conformité), **1 est faux** :

- **12-02c, HCNT** (`CONTRE-FIDELITE-B.fr.md`). La réfutation conclut « code conforme ». Or ST-058-R2, tableau 2.3
  (p. 24 du manuel), place H8-H0 dans les bits 9-1 en mode normal (bit 0 invalide) et H9-H0 dans les bits 9-0 en
  haute résolution : le registre vaut environ `pos >> 1` avec la mesure de `pos` du code. `saturn_devices.c:73` écrit
  `pos >> 2`, donc la moitié. `tests/test_saturn_hblank.c:32` attend la valeur du code (25). Le même tableau 2.4
  décale aussi VCNT, ce que d'après mes connaissances les émulateurs ne font qu'en double entrelacé (non vérifié) :
  mesurer les deux avant de corriger, et rejouer les films.

Les autres verdicts Saturn (154 confirmés, 25 incertains, 48 sans objet) n'ont pas été échantillonnés.

## 4. Corrections

**Tests.** Chaque correction console lue a un test, et les messages de commit disent l'avoir vu en échec (non vérifié
ici). Côté Saturn, plusieurs tests sont dans ce dépôt, committés juste après la correction m0boy, sans mention d'un
échec préalable. Seule exception sans test trouvée : `7966c95f` (Neo Geo, tranches 68000), un changement d'ordonnancement
présenté comme une optimisation.

**Tests modifiés** (`test_saturn_native`, `test_saturn_scsp_dsp`, `test_snes_runtime`, `test_pce_e2e`,
`test_pce_vdc`, `test_pc_target`) : les changements suivent la référence citée ou corrigent une erreur du test. Aucun
ajustement de complaisance trouvé.

**Contre la référence** : aucune correction fausse trouvée parmi celles lues (NES APU et PPU, Mega Drive DMA fill,
VSRAM, PSG, SNES LoROM, DSP-1, demi-teinte, SMS compteur H et coïncidences, Neo Geo ports et palette, PC Engine ADC et
`$1402`, Saturn erreur d'adresse, DMA SCSP, ODD). Ce n'est pas une revue exhaustive, et Saturn VDP1/VDP2 n'a été
contrôlé que par la présence de tests.

**Corrections suspectes ou incomplètes**, à `72b08e64` :

1. **PC Engine, `JMP (abs)`** : l'interpréteur ne replie plus la page (`349043e8`), l'émetteur si
   (`recompiler/src/system/pce/emitter.cpp:735`). **Le natif diverge de l'interpréteur.** Signalé « à transmettre »,
   pas fait.
2. **PC Engine, HuCard 384 Kio** : `huc6280_map` a un nouveau découpage, `ctx_byte` de l'émetteur lit toujours
   `banque * 0x2000` (`emitter.cpp:161`) : mauvais octets pour les banques `$20-$2F`, banques `$40-$7F` non traduites.
3. **SNES** : l'émetteur garde l'ancienne fenêtre DSP-1 HiROM (`emitter.cpp:837`, `$00-$0F`) et ne compile pas les
   banques hautes LoROM ; ExHiROM n'est corrigé nulle part. La fenêtre DSP-1 LoROM des cartes à RAM (`$20-$3F`,
   `$60-$6F`, Fullsnes) n'est signalée ni par l'audit ni par la correction.
4. **SNES, compatibilité dans le cœur** : `s9x_idle_skip`, un réglage de vitesse par son nom, commande maintenant la
   carte SRAM `$6000` et la demi-teinte.
5. **Films** : aucun rejeu pour NES, Game Boy, SMS/MSX, SNES concernés, profil PC Engine TurboNyma, Saturn VDP1/VDP2.
   La fiche Neo Geo dit qu'aucun film n'a été rejoué alors qu'un film Metal Slug complet se synchronise : à rejouer
   pour `6f6f3c78` et `7966c95f`. Saturn : la correction `ISEL`/`IMXL` déplace des trames du film NiGHTS et les
   corrections coûtent +2 à +3 % (consigné dans `targets/saturn/PERF.fr.md`).

Les points « à transmettre » (PC Engine 9 et 10, SNES 1, 3, 4, Game Boy 1 et 11, NES 26, 27, 32) n'ont pas de liste
unique ni de responsable : ils vont se perdre.

## 5. Protocole de la prochaine tournée

1. **Manifeste des références** : liste des fichiers avec taille et empreinte, produite par script à la fin ; tout
   document cité doit y figurer avec un texte non vide. Un échec de téléchargement s'écrit dans le rapport. Interdire
   `2>/dev/null` sur les lectures de références.
2. **Citation vérifiable** : pour chaque « divergent », le fichier, la ligne du document et un extrait court, contrôlés
   par script. Sinon, statut « non vérifié ».
3. **Sources** : documentation du matériel d'abord ; une source d'émulateur est permise seulement si elle est nommée
   comme telle et ne suffit pas à dire « divergent ».
4. **Profils de compatibilité** : avant de proposer une correction, chercher les commentaires, variables et patchs qui
   calent la valeur sur un émulateur, et dire quel film la protège.
5. **Trois chemins par écart** : interpréteur, émetteur, rendu GPU. Un poste « traducteur » obligatoire par cœur, et un
   audit à part pour les traducteurs communs Z80 et 6502.
6. **Exécution permise aux tests** synthétiques et aux suites de conformité publiques (vecteurs par instruction), dans
   un répertoire de build jetable.
7. **Contre-vérification** : relire la référence, pas seulement le code ; inclure un tirage d'au moins 20 % des écarts
   faibles ; un réfuté s'appuie sur une citation, pas sur une impression.
8. **Corrections** : test d'après la référence vu en échec (commande et résultat consignés), même commit ou commit
   jumeau nommé ; toute correction d'interpréteur vérifie l'émetteur dans la même session, ou ouvre une ligne dans une
   liste unique des restes.
9. **Gravité** : une catégorie à part pour les droits et le contenu du dépôt, hors de l'échelle « impact sur les jeux ».

## Actions, par priorité

1. Décider du sort de `neogeo_bios_boot.h` dans le dépôt public m0boy (propriétaire).
2. Aligner l'émetteur PC Engine : `JMP (abs)`, puis découpage 384 Kio, avec un test natif contre interpréteur.
3. Mesurer puis corriger HCNT (et trancher VCNT) ; corriger le test et le verdict 12-02c.
   Fait le 27 décembre 2026 : HCNT corrigé d’après le tableau 2.3 (`saturn_hblank`) ; VCNT inchangé (raison à la
   ligne 12-02c de `platform/saturn/CONFORMITE.fr.md`).
4. Marquer faux l'écart Mega Drive 23 ; corriger les deux références inexistantes dans les rapports.
5. Ouvrir une liste unique des « à transmettre » dans ce dossier ; traiter l'émetteur SNES (DSP-1, banques hautes,
   ExHiROM avec le runtime).
6. Sortir de `s9x_idle_skip` les réglages de compatibilité qui ne sont pas de la vitesse.
7. Rejouer le film Metal Slug (Neo Geo), et les films disponibles pour les profils PC Engine et Saturn.
8. Auditer les traducteurs, à commencer par le Z80 commun.
9. Appliquer les changements de protocole avant la tournée suivante ; contre-vérifier WonderSwan, Vectrex, M0+ et DOS
   avec eux.
