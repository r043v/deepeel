# Saturn : écarts vérifiés et plan de mise en conformité

Suite de `FIDELITE.fr.md` (audit du 27/12/2026). Ce document ne retient que ce qui a été **revérifié** : ligne de code et
manuel Sega. Code de référence : m0boy `targets/saturn`.

**État : chaque écart a une ligne : VDP1 et VDP2 aux §1 et §2, les autres au §5, toutes jugées sur code et manuel. Les écarts confirmés de cette passe sont corrigés avec leur test : cartouche ROM CS0 et sources DMA A-bus, `SYSRES`, souris et multitaps SMPC, timers SCU 0/1 et facteur DMA 5, modes `TVMR` ; les rares lignes encore écartées au §5 donnent leur raison.**

**Lot du 28/12 (soir)** : les écarts des §1 et §2 qui n’avaient pas de ligne sont classés (tableau à la fin du §2) ; deux mises à l’écart qui touchaient des jeux du commerce sont corrigées, le changement de disque (CD-02a) et la carte RAM 8 Mbit (CART-02a). Film NiGHTS non rejoué.

**Relecture du 28/12 : l'état sauvegardé contient désormais les compteurs et l'état des timers SCU 0/1, le niveau Sound Request, le mode TVM d'effacement VDP1 et le drapeau `SYSRES`, rangés dans les trous de padding de `SaturnState` et `SaturnStateDump` : tailles 8 499 680 et 8 499 648 octets et offsets de tous les champs existants inchangés (vérifié par `pahole` avant/après). Un état sauvegardé en cours de ligne avec les deux timers actifs rejoue les mêmes IRQ aux mêmes horloges (`saturn_state`, `saturn_fidelity_state-save`).**

## 1. VDP1

### Confirmés

| N° | Écart | Code | Impact | Effort |
|----|-------|------|--------|--------|
| V1-1 | `MON` (MSB ON) jamais appliqué : la commande écrit sa couleur au lieu de ne mettre que le bit 15 du point déjà présent (ST-013 p. 97) | `saturn_vdp.c` `v1_plot` et chemins par lignes, `vdp1_draw.glsl` | élevé (ombres et fenêtres VDP2) | M |
| V1-2 | Gouraud perdu en modes 6 et 7 (seul le mode 4 ombre) (p. 95) | `saturn_vdp.c:618`, `vdp1_draw.glsl` | élevé | M |
| V1-3 | Pas de Gouraud sur les lignes et polylignes (p. 64) | `saturn_vdp.c` `v1_line` | moyen | S + GPU |
| V1-4 | `COPR`, `LOPR` et `MODR` jamais alimentés : `COPR` n'est jamais écrit, `MODR` n'existe pas (p. 52-58) | `saturn_devices.c:885-887` | moyen (jeux qui attendent sur ces registres) | S |
| V1-5 | `EDSR` à la mise sous tension : le bit est posé dans l'octet haut (`$0100`) au lieu de `BEF` | `saturn_devices.c:455` | faible | S |
| V1-6 | Modes rotation 16/8 et HDTV de `TVMR` non dessinés | `saturn_vdp.c:903` | faible (rares) | L |

**V1-1 à V1-5 corrigés le 27/12** (m0boy `61945c2c`, `f1d34490`, `fd7a35ea`, `403790e1`, `1e8b2e41` ;
`saturn_vdp1_manual_test`, parité CPU/Vulkan). Films de référence non rejoués. Restent à trancher par une mesure :
temps de la table Gouraud hors mode 4, `BEF` au départ du dessin.

### Réfutés (l'audit se trompait)

- Effacement « faux en 8 bits par point » : en écrivant des mots de 16 bits par groupes de 8, `v1_erase` couvre bien 16
  points par unité, comme le demande le manuel (p. 47).
- Effacement « faux en double entrelacement » : le dessin range déjà les lignes à demi-hauteur ; le registre, que le
  manuel demande de programmer à la moitié, s'applique tel quel.
- Commandes 7 et 11 : interdites par le manuel, leur traitement n'est pas un écart.

### Incertains (à trancher par une mesure ou un test)

- Sprite à point de zoom : largeur `W+1`. Reprise après dépassement de trame par `COPR`. Comportement d'`ENDR`.
  Temps par commande (le manuel n'en donne pas).

## 2. VDP2

Deux rendus : le logiciel (`saturn_render`) et le Vulkan (`vdp2.comp`). La plupart des écarts ne touchent que le logiciel,
utilisé par `deepeel`, les comparaisons et la fenêtre sans Vulkan.

### Confirmés, rendu logiciel seulement

| N° | Écart | Preuve | Impact | Effort |
|----|-------|--------|--------|--------|
| V2-1 | Calcul de couleur **par ratio absent** (seule l'addition existe) : l'image du dessus est opaque | `CCRxx` (`$100`-`$10C`) jamais lus, `add_screens` seul | élevé | M |
| V2-2 | Ombres absentes | `SDCTL` jamais lu | élevé | M |
| V2-3 | Priorité spéciale et calcul de couleur spécial absents | `SFPRMD`, `SFCCMD` jamais lus | moyen | M |
| V2-4 | Écran de ligne absent | `LNCL` jamais lu | moyen | M |
| V2-5 | Mosaïque absente | `MZCTL` lu seulement pour le défilement par cellule | moyen | M |

### Confirmés, les deux rendus

| N° | Écart | Impact | Effort |
|----|-------|--------|--------|
| V2-6 | `EXTEN` et écran externe absents | nul (matériel additionnel) | — |

### Réfutés

- Largeur d'image (`HRESO`) : correcte.
- `PLSZ=10` traité comme 2×2 : le manuel déclare cette valeur invalide (« Do not set »).

### À revérifier

- Fenêtres par ligne signées (logiciel), défilement par cellule partagé NBG0/NBG1, zoom sur fonds à cellules.
- GPU : `RBG1` partiel, gradation, « screen-over » 2, répartition 2:1:1 du calcul étendu, mosaïque partielle.
- Bit de champ `ODD`, entrelacement simple.

**V2-1 à V2-5 corrigés le 27/12** dans le rendu logiciel (m0boy `6de1db62` à `6b5f0834`, `saturn_vdp2_effects_test`,
parité logiciel/Vulkan sur scènes aléatoires ; le shader avait lui aussi des écarts sur les sprites, les ombres et la
mosaïque).

**Restes corrigés ensuite** (m0boy `153143ac`, `4d0b3cbd`, `52d499aa` ; `saturn_vdp2_effects_test`, 4000 scènes aléatoires
sans écart entre CPU et Vulkan) :

| Écart (ST-058) | Verdict | Suite |
|----------------|---------|-------|
| Gradation, rendu logiciel | confirmé | corrigé pour les sprites et NBG0 à NBG3 (`gradation`) |
| Gradation, shader : numéro `BOKN` pris pour le numéro de couche | confirmé | corrigé (parité) |
| Gradation de RBG0 et RBG1, absente des deux rendus | confirmé | écarté : effet rare, aucun jeu identifié |
| RBG1, rendu logiciel | confirmé | corrigé (`rotation`) |
| RBG1 en image bitmap, shader : limite prise sur RBG0 | confirmé | corrigé (parité) |
| Tables de coefficients, RPMD 2, rendu logiciel | confirmé | corrigé (`rotation`) |
| Couleur de ligne des coefficients, shader : dépendait de l'ordre des deux RBG | confirmé | corrigé (parité) |
| Défilement vertical par cellule partagé NBG0/NBG1, rendu logiciel | confirmé | corrigé (`cell_scroll_both`) |
| Fenêtres par ligne signées, rendu logiciel | réfuté | une fin négative vide la ligne, un début négatif vaut 0 |
| Zoom sur fonds à cellules | réfuté | le zoom s'applique aux cellules comme aux images bitmap |
| « Screen-over » 2 | réfuté | le rendu logiciel rend le point transparent |
| Répartition 2:1:1 du calcul étendu | réfuté | déjà obtenue (ligne 2, deuxième 1, troisième 1) |
| Calcul étendu en mode CRAM 1 ou 2 avec une troisième image à palette (4:0:0) | confirmé | écarté : aucun des deux rendus ne suit le format des images, effet marginal |
| Bit `ODD` de TVSTAT figé en entrelacement | confirmé | corrigé (`odd-field`, voir 12-02a) |
| Entrelacement simple densité | confirmé | écarté : image identique sur les deux champs |
| `EXLTFG`, `EXSYFG`, écran externe (V2-6) | confirmé | écarté : matériel additionnel |
| V1-6 : `TVMR` rotation 16/8 et HDTV | confirmé | corrigé : dessin 8bpp 512×512 (rotation 8), lecture tournée par le paramètre A de VDP2 (rotation 16/8), mode moniteur 480 lignes 2×2 (HDTV), effacement associé, logiciel et Vulkan (`saturn_vdp1_manual_test` `tvmr`, `saturn_vdp2_effects_test`, `saturn_tvmr_test`) ; ST-013 §4.1 tableau 4.2, ST-058 §6.4. Graine de reset `TVMR` `0x0000` confirmée avec le BIOS réel US 1.00a sur NiGHTS : écriture `TVMR=0x0000` aux trames 43, 77, 422, 555 et 558, lecture `0x00` à l'entrée IP `0x06002e00` (trame 680, pas 188 747 089), même en forçant la graine à `0x03` avant le BIOS. |
| Sprite à point de zoom en `W+1`, `ENDR`, reprise par `COPR`, temps par commande | incertain | inchangé (voir §1) |
| Effacement VDP1 en 8 bits et en double entrelacement, commandes 7 et 11 | réfuté | voir §1 |
| Manches de personnages hachées (§1.9 de l'audit) | incertain | modes 6 et 7 corrigés (V1-2) ; le symptôme n'a pas été revu en jeu |

### Écarts des §1 et §2 sans ligne jusqu’ici (28/12)

Relecture entrée par entrée des §1 et §2 de `FIDELITE.fr.md` : ceux-ci n’avaient pas de ligne ci-dessus.

| Écart | Verdict | Suite |
|-------|---------|-------|
| VDP1, FBCR : changement manuel non distingué par les écritures de FCM/FCT | réfuté | une écriture avec FCM=1 arme le mode manuel, FCT choisit changement ou effacement (`saturn_devices.c` `vdp1_exchange`) ; FCM=0 avec FCT=1 est interdit (ST-013 §4.2). L’échéance au front de ligne après VBlank OUT reste une mesure |
| VDP1, effacement : X1≥X3 ou Y1>Y3 | réfuté | un point, huit en rotation et HDTV (`v1_erase`, essai `saturn_vdp1_manual_test`) |
| VDP1, mode 5 : seuils des codes transparent et de fin | écarté | ils ne diffèrent que sur 0001H-7FFEH, « setting prohibited » (ST-013, mode RGB) |
| VDP1, tracé des lignes et polylignes différent des quadrilatères | incertain | ST-013 ne donne pas d’algorithme de parcours |
| VDP1, pré-découpage des lignes en mode « extérieur » | écarté | coût de tracé seulement, sans mesure |
| VDP1, framebuffer de 512 points quelle que soit la résolution | réfuté | c’est le format du framebuffer (ST-013 §4.1) |
| VDP2, fenêtre de calcul de couleur sans bits d’activation propres | réfuté | WCTLD bits 8-15 (CCW0A à CCLOG) ont la disposition des autres fenêtres, que le code lit par l’octet haut (ST-058 ch. 8) |
| VDP2, mosaïque verticale en rotation et conflit avec le défilement par cellule (shader) | réfuté | `vdp2.comp` `mosaicPos` ne prend que l’horizontale en rotation et coupe le défilement par cellule sous mosaïque |
| VDP2, CRMD=3 lu comme le mode 2 | écarté | valeur interdite (ST-058 §3.2) |
| VDP2, VRAM de 8 Mbit (VRAMSZ) | écarté | extension qu’aucune console ne porte |
| VDP2, relecture des registres en écriture seule | écarté | un programme valide ne les relit pas |

## 3. SH-2, bus, SCU, SMPC, bloc CD

Entrée : `CONTRE-FIDELITE-A.fr.md`. Rejugés ici : ses défauts confirmés d'impact moyen ou élevé, contre le code et les
documents. Les autres (impact faible ou nul) n'ont pas été rejugés. Les identifiants sont ceux du rapport.

**Le bulletin ST-210 (« SCU Final Specs: Precautions ») prime sur le manuel SCU ST-097 quand ils diffèrent** : le
rapport ne l'a pas utilisé.

### Confirmés et corrigés

| N° | Écart | Preuve | Test (`test_saturn_fidelity`) |
|----|-------|--------|-------------------------------|
| SH2-01b | Erreur d'adresse : le PC empilé était celui de l'instruction fautive | manuel SH7604 §4.3.2 : adresse de l'instruction qui suit la dernière exécutée | `address-error` (droit et slot de délai) |
| SH2-07d | Capture d'entrée : FRC jamais copié dans ICR | manuel SH7604 §11.2.3 | `input-capture` |
| SCU-01b | RUP et WUP sans effet : un DMA relancé recopiait le même bloc | manuel SCU §2.1 (figure 2.7, mode indirect) et §3.2 | `dma-update` |
| SCU-02a | Facteurs Timer 0 et Timer 1 jamais déclenchés | ST-210 n° 21 | `dma-timer` |
| SCU-01e, MEM-04c | DMA SCU refusé en lecture de la RAM cart. Seule cette source A-bus est ajoutée ; l'écriture A-bus reste refusée | ST-210 n° 1, ST-TECH-47 §7 | `dma-abus` |
| SCU-07d | DMA DSP de compte 0 : 2^32 tours (blocage) au lieu de 256 mots | compteur de 8 bits | `dsp-dma-zero` |

**Lot suivant** (relecture du §5, détail ligne par ligne au §5) : SH2-01c, 04b (DIVU), 04d, 04e, 04f, 07e, 07f, 08d,
SCU-01d, 07c, SMPC-03b, CD-05b, 06a, 09c, 11a (Form 2) et 12-02c. Essais `test_saturn_fidelity` (`exceptions`,
`ftcsr-write`, `ocr-read`, `divu-interrupt`, `dsp-dma-vdp2`, `dma-long-table`, `wtcsr-reserved`, `nmi-request`),
`saturn_cd` et `saturn_hblank`, chacun vu en échec avant sa correction.

Contrôle : les 39 essais `saturn*` passent hors Vulkan (`test_saturn_vulkan` ne compile pas sur les têtes actuelles,
indépendamment de ces corrections). Film NiGHTS rejoué par l'hôte interprète (12 000 trames, HLE et BIOS) : horloge
identique, seuls les deux octets d'ICR diffèrent dans l'état. Le portage natif, non reconstruit alors, l'a été
ensuite (voir ci-dessous).

Restent de ces postes : facteur DMA 5 (Sound Request, il faut mémoriser le front), sources A-bus ROM et dummy.

**SH2-04a corrigé ensuite** (m0boy `968b1d4d`, essai `slave-blank`) : HBlank (IRL2, vecteur 65) et VBlank (IRL6,
vecteur 67) de l'esclave, masqués par son seul SR ; le HLE pose un `rte` à ces deux vecteurs de l'esclave. Les signaux à
niveau sont approchés par une demande par période de blanking.

### Confirmés : traitement de cette passe

| N° | Écart | Traitement |
|----|-------|------------|
| SCU-04a | Timer 0 compté depuis le début de trame et non depuis VBlank OUT | ST-210 n° 30 le confirme. Corrigé : compteur remis à zéro à VBlank OUT et incrémenté à chaque HBlank, T0C=0 au VBlank OUT et 1..263 sur les lignes (`test_saturn_fidelity` `scu-timers`) ; les IRQ HBlank source 2 restent sur les lignes actives par défaut Mesure NiGHTS (12 000 trames contre Saturnus 2.2.1) : `origin/main` et `fid-saturn` ont le même premier écart persistant (trame 705, 4 octets `+0xc8f94`/`+0xc9068` ; trame 3537 en les ignorant) ; le changement de phase est conservé. |
| SCU-04b | Timer 1 : ni T1S ni décompte à 7 MHz | ST-210 n° 31. Corrigé : T1S chargé au HBlank si arrêté (0 = 512), décompte à 7 MHz (4 horloges maître), T1MD bit 8 (`test_saturn_fidelity` `scu-timers`) |
| SCU-05a | ASR0, ASR1, AREF jamais appliqués | écarté : attentes programmables des cartouches A-bus ; aucun jeu du commerce ne dépend de leur durée, accès instantané reste plus permissif (ST-097 §3.6) |
| CD-06b | Seek immédiat, sans état SEEK | écarté : déplacement calé sur le modèle Saturnus ; ST-162 §4.2 ne fixe que la position et des bornes de durée, aucun jeu identifié n’exige l’état intermédiaire |
| SMPC-03a | `SYSRES` absent | corrigé (`test_saturn_fidelity` `sysres`) : reset général après 100 ms, HLE et BIOS, RAM de sauvegarde conservée (ST-169 §2.3) |
| SMPC-06a, 06b | Souris, clavier, autres manettes, multitap | souris et multitaps SEGA Tap/6P corrigés (`saturn_pad`, ST-169 tableaux 3.7, 3.16, 3.17, 3.21) ; clavier et périphériques à verrou non couverts |
| MEM-01a | Cartouche ROM de données | corrigé : image CS0 fournie par l’hôte (`--cart-rom`), lecture/alias cache et conservation au reset (`cart-rom`) ; ST-TECH-46 §1, §6, ST-097 §1.2 |

### Réfutés (la contre-vérification se trompait)

| N° | Motif |
|----|-------|
| SCU-01c | La table indirecte est bien {nombre d'octets, destination, source \| fin} : ST-210 n° 25 (« the write address and read address have been reversed », 3 mots longs). Le rapport s'appuie sur la figure 2.8 du manuel préliminaire. Code et `test_saturn_scu_dma` conformes |
| SCU-02b | `DSTP` (arrêt forcé) est supprimé du matériel et son écriture interdite (ST-210 n° 14) |
| SCU-02c | `DSTA` (état DMA) est supprimé (ST-210 n° 13) |

### Incertains

| N° | Motif |
|----|-------|
| SCU-07e | En lecture, le code ne retient que le bit 16 du champ d'addition. ST-210 n° 16 et 27 interdisent les autres valeurs ; le codage exact du pas « 1 » par l'assembleur DSP n'est pas établi par les documents. Inchangé (modèle Saturnus) |
| CD-12a | Une commande non gérée répond un statut normal. `REJECT` vaut pour une commande mal formée (ST-162) ; rejeter des commandes réelles seulement non implémentées ne serait pas plus fidèle |

### Film de référence après ces corrections

Portage natif reconstruit, HLE, NiGHTS en entier (69 110 trames), comparé à la référence `main6`. La scène est identique
sur toutes les trames et le temps de jeu final aussi. Le temps de jeu diffère sur **trois trames isolées** (41909, 42959,
44561), rattrapé à la trame suivante. La cause est la correction `ISEL`/`IMXL` du DSP son (m0boy `ac287b65`, trouvée par
dichotomie) : le DSP traite désormais son entrée. La correction suit ST-077 et est conservée. SH2-04a ne change ni la
scène ni le temps (seuls diffèrent 4 octets à l'offset 1300 de chaque enregistrement, dès le premier ; interprétés comme
une empreinte mémoire qui voit les deux nouveaux vecteurs). Le film n'a pas été rejoué avec le vrai BIOS.

## 4. Plan de mise en conformité

Chaque lot : un test qui échoue d'abord, écrit d'après le manuel (pas d'après un émulateur), la correction dans les deux
rendus quand les deux sont concernés, puis le rejeu des films de référence. Un écart volontaire (mesure sur une
référence) n'est retiré que si le matériel ou le manuel le dément.

| Lot | Contenu | Pourquoi dans cet ordre | Contrôle |
|-----|---------|-------------------------|----------|
| 1 | V1-1, V1-2, V1-3 : attributs de tracé du VDP1 | visibles dans les jeux, logiciel et GPU ensemble | tests de points VDP1, parité CPU/GPU |
| 2 | V1-4, V1-5 : registres du VDP1 | petits, peuvent débloquer des jeux | test de registres |
| 3 | V2-1, V2-2 : ratios et ombres en logiciel | le rendu de référence des comparaisons doit être juste avant tout le reste | parité logiciel/Vulkan sur scènes construites |
| 4 | V2-3, V2-4, V2-5 | fin de la parité logiciel/Vulkan | idem |
| 5 | SH-2, SCU, SMPC, bloc CD | après contre-vérification ; touche la synchronisation | films TAS |
| 6 | SCSP, 68000, HLE, sauvegarde, horloges | idem | tests son, films |

Règle pour tous les lots : `desync` sur le premier écart avec la référence, et la documentation à jour à chaque étape.

## 5. Tableau des défauts des sections 3 à 13 de `FIDELITE.fr.md`

Identifiants de `CONTRE-FIDELITE-A.fr.md` et `-B.fr.md`, qui découpent chaque écart de l'audit en défauts élémentaires.
La colonne « Jugé » dit d'où vient le verdict : **ici** (code et manuel relus) ; toutes les lignes le sont. La preuve
code est un `fichier:ligne` de m0boy `targets/saturn/runtime` (ou `targets/m68k/runtime`) au moment de la relecture.
Une ligne « écarté » donne sa raison ; « inchangé » : aucun document ni mesure ne fixe la valeur.

| N° | Écart | Verdict | Jugé | Suite |
|----|-------|---------|------|-------|
| SH2-01a | Saturation MAC.L en débordement négatif « suspecte » (audit : à … | réfuté | ici | `sh2.c:1385` ; programmation SH-2 §6 MAC.L |
| SH2-01b | Erreur d'adresse sur accès non aligné : PC sauvegardé = instruction … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `address-error`) |
| SH2-01c | Masque d'interruption I3-I0 modifié à 0xF lors de l'erreur d'adresse | confirmé | ici | corrigé : le masque n’est plus forcé à 15 (`test_saturn_fidelity` `address-error`) — `sh2.c:1931` ; SH7604 §4.1.2 |
| SH2-01d | Erreur d'adresse DMAC : arrêt du CPU au lieu du vecteur 10 / bit AE | confirmé | ici | écarté : seul un DMA programmé sur une adresse non alignée l’atteint (défaut du programme) ; l’arrêt le signale — `sh2.c:1608` ; SH7604 §9.3.8, tableau 4.3 |
| SH2-02a | Pipeline SH7604 5 étages remplacé par un modèle d'états + bus | sans objet | ici | `sh2.c:117` ; SH7604 §2.3, tableau 2.7 |
| SH2-02b | Réponse aux interruptions : 5 états et capture pipeline « approchés » | incertain | ici | inchangé : temps, le minimum du manuel ne fixe pas la capture ; pas de mesure — `sh2.c:1817` ; SH7604 §5.5, tableau 5.8 |
| SH2-03a | Le fetch d'instruction n'utilise pas le cache ; ID sans effet ; … | confirmé | ici | écarté : cache d’instructions : touche les temps, sans mesure (modèle calé sur une référence) |
| SH2-03b | Fenêtres directes du cache : alias de régions réservées acceptés … | confirmé | ici | écarté : ne concerne que des adresses réservées, qu’un programme correct n’accède pas — `sh2.c:515` ; SH7604 §8.4 (cache) |
| SH2-04a | IRL3-0 / ICR non modélisés, y compris les interruptions … | confirmé | ici | corrigé (m0boy `968b1d4d`, `test_saturn_fidelity` `slave-blank`, memscan `a97c65d1`) |
| SH2-04b | Niveau/vecteur SCI et DIVU non décodés (IPRA bits 15-12, IPRB bits … | confirmé | ici | DIVU corrigé (`divu-interrupt`) ; SCI écarté : aucun périphérique série, aucun événement à lever — `sh2.c:1044` ; SH7604 §5.2.5, §5.3.1 |
| SH2-04c | Vecteur d'interruption compare-match BSC absent | confirmé | ici | écarté : interruption du compteur de rafraîchissement du BSC, réglé par le BIOS ; aucun jeu ne l’emploie comme timer (RTCSR non modélisé) — `saturn_devices.c:246` ; SH7604 §7.2.6, tableau 5.4 |
| SH2-04d | Instruction illégale (vecteur 4) : arrêt du CPU au lieu de … | confirmé | ici | corrigé : vecteur 4 à l’exécution, arrêt gardé dans l’exploration (`stop_on_fault`, `exceptions`) ; portage natif inchangé — `sh2.c:2042` ; SH7604 §4.5.4, tableau 4.11 |
| SH2-04e | Instruction illégale dans un slot / instruction de branche dans un … | confirmé | ici | corrigé : vecteur 6, destination du branchement empilée (`exceptions`) — `sh2.c:2129` ; SH7604 §4.5.3, §4.6.1 |
| SH2-04f | Fetch sur adresse impaire ou depuis l'espace on-chip : arrêt au … | confirmé | ici | corrigé : erreur d’adresse, vecteur 9 (`exceptions`) ; exploration : arrêt — `sh2.c:1976` ; SH7604 §4.3.1 |
| SH2-04g | Reset manuel non distingué (BSC/UBC/FMR à conserver) | confirmé | ici | écarté : rien sur la console n’émet de reset manuel — `saturn_devices.c:486` ; SH7604 §4.2 |
| SH2-04h | VBR initialisé à 0x06000000 (WRAM) au reset au lieu de 0x00000000 | confirmé | ici | écarté : le BIOS réel repose VBR avant le jeu ; le HLE pose sa table en WRAM |
| SH2-05a | Interruption de débordement DIVU (OVFI) jamais levée | confirmé | ici | corrigé avec SH2-04b (`divu-interrupt`) — `sh2.c:1044` ; SH7604 §10.2.3 |
| SH2-05b | Résultat de débordement avec OVFIE=1 : algorithme divu64_partial … | incertain | ici | inchangé : le manuel ne donne pas l’algorithme intermédiaire (suivi de Mednafen) — `sh2.c:997` ; SH7604 §10.3.3 |
| SH2-05c | Cas INT_MIN / -1 et quotient 2^31 : pas de débordement ni … | confirmé | ici | écarté : le manuel énonce la règle générale, mais Mednafen et Ymir (`sh2_divu.hpp`), établis sur matériel, rendent `$80000000` sans débordement ; sans console, on garde leur résultat — `sh2.c:1020` ; SH7604 §10.3.3 |
| SH2-05d | Timings DIVU « conformes » : 39 cycles / 6 cycles (débordement) | incertain | ici | inchangé : 39 et 6 cycles comme le manuel pour 64/32 ; 32/32 à 40 et 8 (origine du pipeline, modèle calé sur une référence) — `sh2.c:1051` ; SH7604 §10.3.1 |
| SH2-06a | Mode de requête ignoré : DREQ externe et requête SCI ne bloquent … | confirmé | ici | écarté : aucune source DREQ ni SCI modélisée ; les jeux connus sont en requête automatique |
| SH2-06b | Mode single address (TA=1) non modélisé | confirmé | ici | écarté : mode à DACK, aucun périphérique externe câblé à DACK — `sh2.c:1060` ; SH7604 §9.3.4 |
| SH2-06c | Mode burst (TB=1) non modélisé | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| SH2-06d | Priorité round-robin (DMAOR.PR=1) non modélisée | confirmé | ici | écarté : seul l’ordre des unités de deux canaux simultanés change, pas les données ; temps sans mesure — `sh2.c:1060` ; SH7604 §9.3.3 |
| SH2-06e | NMIF/AE non modélisés (NMI ne pose pas NMIF ; erreur DMA ne pose … | confirmé | ici | écarté : n’intervient que sur une erreur de programmation DMA ou un NMI pendant un DMA |
| SH2-07a | Horloge externe (CKS=3) non comptée | confirmé | ici | écarté : horloge externe sur FTCI, sans signal sur la console — `saturn_devices.h:24` ; SH7604 §11.2.6 |
| SH2-07b | Sorties OLVLA/OLVLB (FTOA/FTOB) non modélisées | sans objet | ici | `saturn_devices.h:24` ; SH7604 §11.2.2, §11.2.7 |
| SH2-07c | IEDG ignoré / capture sur écriture MINIT-SINIT et non sur front FTI | sans objet | ici | `saturn_devices.c:123` ; Dual CPU bulletin §2.2 |
| SH2-07d | Capture d'entrée : la valeur FRC n'est jamais copiée dans ICR … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `input-capture`) |
| SH2-07e | FTCSR : les drapeaux ICF/OCFA/OCFB/OVF peuvent être écrits à 1 par … | confirmé | ici | corrigé : un drapeau ne peut plus être posé par écriture (`ftcsr-write`) ; la lecture préalable à 1 reste non exigée (les lectures passent par quatre chemins rapides, et un programme qui efface sans avoir lu est fautif) — `sh2.c:1253` ; SH7604 §11.2.5 |
| SH2-07f | OCR A/B : lecture après changement d'OCRS renvoie l'ancien OCR (pas … | confirmé | ici | corrigé (`ocr-read`) — `sh2.c:1290` ; SH7604 §11.2.4, §11.2.7 |
| SH2-07g | Accès 16 bits FRC/OCR non décomposé en deux octets TEMP au niveau bus | réfuté | ici | `sh2.c:1256` ; SH7604 §11.3 |
| SH2-08a | Mode watchdog (reset interne/WDTOVF) non modélisé | confirmé | ici | écarté : le reset par chien de garde ne sert qu’à relancer un programme bloqué — `saturn_devices.h:69` ; SH7604 §12.3.1 |
| SH2-08b | RSTCSR ($FFFFFE83) non implémenté (WOVF/RSTE/RSTS, clés d'écriture, … | confirmé | ici | écarté : RSTCSR ne sert qu’au mode chien de garde (SH2-08a) — `saturn_devices.c:514` ; SH7604 §12.2.3 |
| SH2-08c | OVF ne serait pas effacé par lecture puis écriture 0 | réfuté | ici | `saturn_devices.c:519` ; SH7604 §12.2.2 |
| SH2-08d | Valeurs de reset WDT fausses et bits réservés WTCSR (4-3) effacés … | confirmé | ici | WTCSR corrigé (`wtcsr-reserved`) ; RSTCSR avec SH2-08b — `saturn_devices.c:497` ; SH7604 §12.2.2 |
| SH2-08e | OVF posé aussi en mode watchdog, contrairement à la doc | confirmé | ici | écarté : mode chien de garde seulement (SH2-08a) — `saturn_devices.h:69` ; SH7604 §12.2.2 |
| SH2-09a | MCR/RTCSR/RTCNT/RTCOR absents ; refresh DRAM/SDRAM/pSRAM et modes … | confirmé | ici | écarté : rafraîchissement et modes mémoire, sans effet sur les données ; temps sans mesure — `saturn_devices.c:500` ; SH7604 §7.2 |
| SH2-09b | WCR/BCR2 : largeurs de bus et wait states programmables non … | confirmé | ici | écarté : durées des accès, modèle calé sur une référence ; pas de mesure pour en changer — `sh2.c:564` ; SH7604 §7.2 |
| SH2-09c | Arbitrage SH7604 maître/esclave, bus release et WAIT externe non … | confirmé | ici | écarté : temps d’arbitrage, modèle calé sur une référence — `sh2.c:564` ; SH7604 §7.9 |
| SH2-10a | Machine d'émission/réception SCI absente (seuls les registres sont … | confirmé | ici | écarté : aucun périphérique série — `saturn_devices.c:495` ; SH7604 §13 |
| SH2-11a | User Break Controller absent | confirmé | ici | écarté : contrôleur de points d’arrêt, outil de mise au point — `sh2.c:1182` ; SH7604 §6 |
| SH2-12a | SBYCR jamais lu : SLEEP entre toujours en sleep, jamais en standby | confirmé | ici | écarté : en standby seuls NMI et reset réveillent ; aucun jeu ne l’emploie — `sh2.c:2045` ; SH7604 §14.3 |
| SH2-12b | Module standby (MSTP4-0 de SBYCR) non implémenté | confirmé | ici | écarté : un module arrêté continue ; visible seulement d’un programme qui lirait un module qu’il a arrêté — `saturn_devices.c:486` ; SH7604 §14.5 |
| SH2-12c | Réveil du sleep sur erreur d'adresse DMA absent | confirmé | ici | écarté : avec SH2-01d, défaut de programme — `sh2.c:2045` ; SH7604 §14.2 |
| MEM-01a | Cartouche de données ROM sur A-bus CS0 ($02000000 / $22000000) absente | confirmé | ici | corrigé : image fournie par l’hôte (`--cart-rom`), lecture CS0/alias cache, écritures ignorées, conservation au reset (`test_saturn_fidelity` `cart-rom`) ; ST-TECH-46 §1, §6, ST-097 §1.2 |
| MEM-01b | Cartouche backup CS1 $04000000 (512 Kio, octets impairs, ID $21) … | sans objet | ici | `saturn_bus.c:197` ; ST-097 §1.2 |
| MEM-01c | Zone externe 1 $00190000-$001FFFFF non modélisée (lecture 0) | incertain | ici | inchangé : aucune doc sur cette zone — `saturn_bus.c:44` ; ST-097 figure 1.3 |
| MEM-01d | Modem / NetLink absent | incertain | ici | inchangé : périphérique non documenté, comportement d’une console sans modem — `saturn_bus.c:47` ; aucun document NetLink |
| MEM-02a | Interface SMPC : seule l'interface registres existe ; ports directs … | confirmé | ici | écarté : nul pour les jeux qui passent par INTBACK (ST-TECH-42) |
| MEM-03a | Routage MINIT → FRT esclave, SINIT → FRT maître : l'audit se … | réfuté | ici | `saturn_devices.c:147` ; Dual CPU bulletin §2.2 |
| MEM-04a | RAM cart : seul le mode 32 Mbit (4 Mio, ID $5C) existe ; mode 8 … | confirmé | ici | corrigé : mode 8 Mbit (ID $5A, DRAM0 et DRAM1 de 512 Kio), `--cart-ram-1m` (`test_saturn_fidelity` `cart-ram-8m`) ; ST-TECH-47 §3, §5. Les miroirs hors des deux DRAM ne sont pas documentés : rien n’y répond |
| MEM-04b | Écriture d'initialisation $257EFFFE (mot) ignorée | confirmé | ici | écarté : écriture d’initialisation sans retour ; la carte répond sans elle (plus permissif, sans effet sur un jeu qui l’écrit) — `saturn_bus.c:251` ; ST-TECH-47 §4 |
| MEM-04c | SCU DMA refusé sur la RAM cart (source et destination) alors que la … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `dma-abus`) |
| MEM-04d | Dummy A-bus $05000000 : données non définies et ASR1 (bus … | confirmé | ici | écarté : zone factice, valeurs non définies par la doc — `saturn_bus.c:251` ; ST-097 §3.6 |
| MEM-06a | ASR0/ASR1/AREF (wait states programmables A-bus CS0/CS1/CS2, … | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| MEM-06b | Contention fine SH-2 / DMA / VDP sur le bus non modélisée | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| MEM-06c | « Contention entre les deux SH-2 non modélisée » : affirmation trop … | réfuté | ici | `sh2.c:564` ; Dual CPU bulletin §2.1 |
| MEM-06d | Coûts CS2/lecture CD figés à 16 cycles pour toute largeur de … | incertain | ici | inchangé : temps sans valeur documentée — `sh2.c:939` ; ST-097 §3.6 |
| MEM-07a | Codes de retour des zones ouvertes (CS0/CS1/CS2 non mappées $FF, … | sans objet | ici | `saturn_bus.c:221` ; ST-097 figure 1.3 |
| MEM-08a | Carte du profileur / abstraction deepeel : outil interne, pas un … | sans objet | ici | `saturn_bus.c:221` ; sans objet matériel |
| SCU-01b | Direct/indirect : DxR/DxW ne sont jamais réécrits (RUP/WUP sans … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `dma-update`) |
| SCU-01c | Mode indirect : ordre des champs du descripteur inversé par rapport … | réfuté | ici | ST-210 n° 25 (§3) |
| SCU-01d | Indirect : table > 256 entrées sans code de fin tronquée … | confirmé | ici | corrigé (`dma-long-table`) ; garde à 16384 entrées pour une table sans fin — `saturn_devices.c:439` ; SCU manual §2.1 |
| SCU-01e | Sources/destinations autorisées trop restrictives : A-bus … | confirmé | ici | corrigé : RAM cart (§3, `dma-abus`), ROM CS0 et espace factice acceptés en source DMA, écriture A-bus refusée (`test_saturn_fidelity` `dma-abus-sources`) ; ST-210 n° 1, ST-097 figure 2.2 |
| SCU-02a | Facteurs de démarrage Timer 0 (3), Timer 1 (4) et Sound Req (5) … | confirmé | ici | corrigé : Timer 0/1 (`dma-timer`) et Sound Request sur front montant mémorisé (`dma-sound-request`) ; ST-210 n° 21, ST-097 §2.2 |
| SCU-02b | DSTP $05FE0060 (DMA force-stop) sans effet | réfuté | ici | ST-210 n° 14 (§3) |
| SCU-02c | DSTA $05FE007C (DMA status) reste à 0, jamais calculé | réfuté | ici | ST-210 n° 13 (§3) |
| SCU-02d | Priorité des niveaux 2>1>0, préemption et standby (DxWT/DxBK) non … | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| SCU-03a | Interruptions : « Sound Req jamais levé » — RÉFUTÉ | réfuté | ici | `saturn_devices.c:805` ; ST-097 tableau 2.1 |
| SCU-03b | Interruptions : « System Manager jamais levé » — RÉFUTÉ | réfuté | ici | `saturn_devices.c:724` ; ST-097 tableau 2.1 |
| SCU-03c | Interruptions : PAD interrupt (source 8) jamais levé | confirmé | ici | écarté : ligne du pistolet optique et des périphériques à verrou, non modélisés (SMPC-06a) — `saturn_devices.c:201` ; ST-097 §2.2 (PAD) |
| SCU-03d | Latch SCU (SAT_SCU_LATCH) vs simple bit de statut : écart … | sans objet | ici | `saturn_devices.c:164` ; ST-097 §3.5 |
| SCU-04a | Timer 0 : compteur simulé par k % frame_lines == T0C, référence de … | confirmé | ici | corrigé avec SCU-04a §3 (`scu-timers`) |
| SCU-04b | Timer 1 : pas de décompte à 7 MHz, T1S ignoré, IRQ émise à chaque … | confirmé | ici | corrigé avec SCU-04b §3 (`scu-timers`, `saturn_hblank`) |
| SCU-05a | A-bus : ASR0/ASR1/AREF stockés mais jamais appliqués aux accès … | confirmé | ici | écarté : durées d’attente programmables des cartouches A-bus, sans effet sur les données ; accès instantané plus permissif, aucun jeu identifié n’en dépend — `saturn_devices.c:1833` ; ST-097 §3.6 |
| SCU-05b | RSEL/VER : VER non renseigné (et écriture acceptée), RSEL non exploité | confirmé | ici | écarté : le manuel donne une version 1 à 4 sans dire celle des consoles ; aucune preuve pour en choisir une — `saturn_devices.c:492` ; ST-097 figure 3.32 |
| SCU-05c | AIACK / A-bus externe : pas de cycle d'acquittement, pas de … | confirmé | ici | écarté : aucun périphérique A-bus modélisé ne lève ces lignes — `saturn_devices.c:216` ; ST-097 §3.6, tableau 2.1 |
| SCU-06a | ALU : cas limites de débordement/saturation « non couverts par un … | incertain | ici | inchangé : le manuel ne tranche pas les cas limites — `saturn_scudsp.c:71` ; ST-097 §4.5 |
| SCU-06b | « Destinations D1 0x8/0x9 ignorées » et « source D1 limitée » : pas … | réfuté | ici | `saturn_scudsp.c:71` ; ST-097 §4.5 |
| SCU-06c | « Conditions V/END non testées comme conditions » et « MVI dest … | réfuté | ici | `saturn_scudsp.c:35` ; ST-097 §4.2, tableaux 4.1-4.4 |
| SCU-07a | DMA du DSP : temps de bus et priorité bus « approximatifs » … | sans objet | ici | `saturn_scudsp.c:280` ; ST-097 §4.3 |
| SCU-07b | DMA DSP : chargement de la RAM programme sans vérifier l'arrêt du DSP | incertain | ici | inchangé : le manuel ne dit pas ce que fait un chargement DSP lancé — `saturn_scudsp.c:409` ; ST-097 §2.3, §4.4 |
| SCU-07c | DMA DSP : adresses hors des trois classes (A-bus/B-bus/WRAM) … | confirmé | ici | registres VDP2 corrigés (`dsp-dma-vdp2`) ; les autres adresses hors bus restent ignorées (accès interdit) — `saturn_scudsp.c:292` ; SCU manual §3.1 (B-bus) |
| SCU-07d | DMA DSP : compteur 0 provoque une boucle de 2^32 itérations (do { } … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `dsp-dma-zero`) |
| SCU-07e | DMA DSP : pas de lecture (externe→RAM) dépend de add_mode & 0x2 … | incertain | ici | voir §3 |
| SCU-08a | PPAF.LE (bit15) charge le PC même pendant l'exécution (doc : … | confirmé | ici | écarté : charger PC en marche est interdit par le manuel — `saturn_scudsp.c:514` ; ST-097 §3.3 |
| SCU-08b | PDA ($88, port d'adresse des données) accepté en écriture pendant … | confirmé | ici | écarté : écriture interdite en marche — `saturn_scudsp.c:514` ; ST-097 §3.3 |
| SCU-08c | PR/EP (pause/reprise) agissent même quand EX=0, contrairement à la doc | confirmé | ici | écarté : PR et EP n’ont de sens qu’en marche ; programme fautif seul concerné — `saturn_scudsp.c:514` ; ST-097 §3.3 |
| SCU-08d | Interruption DSP / statut : lecture $80 efface V/END et IRQ ; … | incertain | ici | inchangé : rien de plus dans le manuel — `saturn_scudsp.c:569` ; ST-097 §3.3 |
| SCU-09a | AIACK / interruptions externes A-bus : voir SCU-05c (doublon §5.3) | confirmé | ici | écarté : doublon de SCU-05c — `saturn_devices.c:216` ; ST-097 §3.6 |
| SCU-09b | DSTP/DSTA, AREF/ASR, RSEL/VER : doublons de SCU-02b/02c/05a/05b | confirmé | ici | écarté : doublon de SCU-02b, 02c, 05a, 05b |
| SMPC-01a | MSHON $00 sans effet propre : pas un défaut | réfuté | ici | `saturn_devices.c:1186` ; ST-169 §2.3 |
| SMPC-01b | Durées d'exécution des commandes : 300 cycles maître par défaut, 92 … | confirmé | ici | écarté : temps ; délais calés sur une référence, le manuel donne des durées nominales — `saturn_devices.c:1217` ; ST-169 tableau 2.1 |
| SMPC-02a | CDON $08 / CDOFF $09 absents : le bloc CD n'est jamais éteint/rallumé | confirmé | ici | écarté : un jeu lit son disque tout au long ; l’alimentation du lecteur n’est pas modélisée — `saturn_devices.c:1186` ; ST-169 §2.3 (CDON, CDOFF) |
| SMPC-03a | SYSRES $0D absent : pas de reset général | confirmé | ici | corrigé : reset complet après 100 ms, vecteur de mise sous tension, RAM de sauvegarde conservée (`test_saturn_fidelity` `sysres`) ; ST-169 §2.3 commande 8 |
| SMPC-03b | NMIREQ $18 absent : NMI au maître jamais délivré | confirmé | ici | corrigé (`nmi-request`) — `saturn_devices.c:706` ; ST-169 §2.3 (NMIREQ) |
| SMPC-03c | L'audit affirme que le HLE expose le bouton reset via … | réfuté | ici | `saturn_hle_sys.c:540` ; ST-169 §2.3 |
| SMPC-03d | Reset matériel global absent (bouton reset / reset WDT / séquence … | confirmé | ici | écarté : aucun hôte n’a de bouton reset ; reset par chien de garde : SH2-08a — `saturn_devices.c:704` ; ST-169 §2.3 (RESENAB) |
| SMPC-04a | CKCHG : durée 3 VBlank (~50 ms) au lieu de « 100 ms + » : écart … | sans objet | ici | `saturn_devices.c:1230` ; ST-169 §2.3 (CKCHG) |
| SMPC-04b | CKCHG : reset incomplet des LSI et VRAM conservée contrairement à … | confirmé | ici | écarté : doublon de 12-03b et 12-03c — `saturn_devices.c:1230` ; ST-169 §2.3 (CKCHG) |
| SMPC-05a | SETTIME/SETSMEM : format BCD, cold reset et persistance conformes | réfuté | ici | `saturn_devices.c:488` ; ST-169 §2.5 |
| SMPC-06a | INTBACK : seuls le pad digital (ID $02), le 3D pad (ID $16) et le … | confirmé | ici | corrigé pour la souris SATURN (ID $E3, tableau 3.16) et les manettes des multitaps ; `saturn_pad` ; clavier et périphériques à verrou restent hors modèle (SMPC-06a §3) |
| SMPC-06b | Port status figé $F1 (1 connecteur) : pas de multitap/6P/SEGA Tap … | confirmé | ici | corrigé : SEGA Tap ($04) et SATURN 6P ($16) avec ID par connecteur (`saturn_pad`) ; ST-169 tableaux 3.7, 3.17, 3.21 |
| SMPC-06c | INTBACK status : écrit un 17e octet OREG16 non documenté | confirmé | ici | écarté : OREG16 ne porte rien après un état ; inobservable en suivant le protocole — `saturn_devices.c:529` ; ST-169 §3 (OREG) |
| SMPC-06d | OREG11 (CDRES) reste 0 en permanence | incertain | ici | inchangé : lié à CDOFF, non modélisé (SMPC-02a) — `saturn_devices.c:529` ; ST-169 §2.4 (OREG11) |
| SMPC-07a | Mode direct SH-2 des ports (DDR/PDR/IOSEL/EXLE, protocole série) … | confirmé | ici | écarté : nul pour les jeux qui passent par INTBACK (ST-TECH-42) |
| CD-01a | HIRQREQ : la doc a 14 bits utiles (0-10 + MPEG 11-13), le code 11 + … | confirmé | ici | écarté : bits de la carte MPEG, absente — `saturn_cd.c:24` ; ST-162 §3.1 |
| CD-01b | MPEGRGB et module MPEG absents | confirmé | ici | écarté : carte MPEG en option, non modélisée ; le jeu la déclare absente — `saturn_hle_cd.c:469` ; ST-162 (MPEG) |
| CD-01c | « Port DATATRNS lisible seulement en flux » : pas un écart documenté | sans objet | ici | `saturn_cd.c:1390` ; ST-162 §3.1 |
| CD-02a | DCHG (changement de disque / ouverture plateau) jamais généré hors … | confirmé | ici | corrigé : couvercle et changement de disque (`saturn_cd`, `saturn_mode2`) ; `saturn_host --disc`, touche `F9` — ST-162 §4.1, §5.5 |
| CD-02b | ECPY (fin de copie) jamais levé / commandes copie-déplacement absentes | confirmé | ici | écarté : copie et déplacement de secteurs non servis ; un jeu qui s’en sert est signalé par le compteur `unhandled` — `saturn_cd.c:1040` ; ST-162 §8.2 (copie, déplacement) |
| CD-02c | L'audit dit « DRDY sur … Read File » : inexact | réfuté | ici | `saturn_cd.c:741` ; ST-162 §8.2 (ReadFile) |
| CD-03a | Modèle de seek Saturnus optionnel (référence films) : écart … | sans objet | ici | `saturn_cd.c:386` ; ST-162 §3.3 |
| CD-04a | « Variantes de statut courant/périodique/défaillant » : en réalité … | réfuté | ici | `saturn_cd.c:791` ; ST-162 §8.2.1 |
| CD-04b | Sous-code Q/RW absent : SCDQ posé périodiquement sans données … | confirmé | ici | écarté : les images BIN de 2352 octets ne portent pas les sous-canaux ; position donnée par le rapport d’état — `saturn_cd.c:1132` ; ST-162 §4.3, §7.2.5 |
| CD-05a | Initialisation $04 : ni ouverture/fermeture plateau, ni attente de … | confirmé | ici | le couvercle existe (CD-02a) et `Initialize` le laisse ouvert ; fermeture par la commande écartée, la console a un couvercle manuel — `saturn_cd.c` ; ST-162 §4.1 |
| CD-05b | Set Sector Length $60 ignoré : toujours 2048 octets, Calculate … | confirmé | ici | corrigé, côté lecture : 2336, 2340, 2352 et Form 2 de 2324 octets (`saturn_cd`) — `saturn_cd.c:975` ; ST-162 §5.4, `CDC_SetSctLen` |
| CD-06a | Play Disc : modes de répétition (CDC_PM_REP_*, répétition … | confirmé | ici | corrigé : répétitions 1 à 14 et infinie, compte dans le rapport (`saturn_cd`) — `saturn_cd.c:464` ; ST-162 §4.2, §6.5 |
| CD-06b | Seek $11 : pas de délai/statut SEEK/BUSY, position sautée … | confirmé | ici | écarté : le déplacement suit le modèle Saturnus ; ST-162 §4.2 ne donne que la position et des bornes, aucun jeu du commerce identifié n’exige l’état SEEK intermédiaire — `saturn_cd.c:386` ; ST-162 §4.2 |
| CD-06c | Scan $12 : statut PAUSE + PEND immédiats, aucun balayage réel, pas … | confirmé | ici | écarté : avance rapide audible, employée par un lecteur de CD — `saturn_cd.c:959` ; ST-162 §4.2 (Scan) |
| CD-07a | Get Copy Error $67 renvoie toujours 0 : sans objet tant que copie … | sans objet | ici | `saturn_cd.c:972` ; ST-162 §8.2 (GetCopyErr) |
| CD-07b | Get Sector Info $54 : l'audit affirme qu'il ne renvoie pas les … | réfuté | ici | `saturn_cd.c:962` ; ST-162 §7.2.6 |
| CD-08a | Lecture des filtres/connecteurs (Get Filter … | confirmé | ici | écarté : relectures de réglages ; format des registres absent des documents ; un jeu qui les emploie est signalé par `unhandled` — `saturn_cd.c:1040` ; ST-162 §8.2 (filtres) |
| CD-08b | Chaînage des filtres limité à 24 sauts (protection boucle infinie) | sans objet | ici | `saturn_cd.c:284` ; ST-162 §5.3 |
| CD-09a | ISO9660 : pas de multi-session (volume descriptor de la première … | confirmé | ici | écarté : les disques de jeu Saturn ont une seule session — `saturn_cd.c:626` ; ST-162 §6.1 |
| CD-09b | « Sous-répertoires imbriqués non lus au-delà de la table courante » … | réfuté | ici | `saturn_cd.c:671` ; ST-162 §8.2 (ChgDir) |
| CD-09c | Buffer plein : le code reste en PLAY et pose BFUL sans passer en … | confirmé | ici | corrigé (`saturn_cd`) — `saturn_cd.c:460` ; ST-162 §4.2 |
| CD-10a | Authentification $E0/$E1 : vérifie seulement le préfixe « SEGA … | confirmé | ici | écarté : plus permissif pour les seuls disques non licenciés — `saturn_cd.c:191` ; ST-162 §3.3 |
| CD-11a | CD-XA : sous-code et ADPCM XA non décodés ; Form2 traité comme 2048 … | confirmé | ici | Form 2 corrigé avec CD-05b ; le bloc CD ne décode pas l’ADPCM XA (le SH-2 le fait) — `saturn_cd.c:267` ; ST-162 §5.4 |
| CD-11b | Sous-code Q/RW : déjà couvert par CD-04b (doublon de §7.2) | confirmé | ici | écarté : doublon de CD-04b — `saturn_cd.c:1132` ; ST-162 §4.3 |
| CD-12a | Commandes et fonctions absentes listées au §7.2 : FAD search, … | incertain | ici | voir §3 |
| CD-13a | Test : l'audit dit « aucun test » pour les commandes absentes ; en … | sans objet | ici | couverture de test, pas un écart au matériel — `saturn_cd.c:767` ; sans objet matériel |
| SCSP-01a | La pile SOUS ($100600-$10067F) n'est pas exposée/relue dans les … | confirmé | ici | écarté : pile SOUS lue par les seuls outils de diagnostic |
| SCSP-01b | STWINH (bit SI) ignoré | confirmé | ici | écarté : STWINH rarement posé ; effet limité à la FM |
| SCSP-01c | « Débit exact de lecture à la limite de la RAM sonore » (partiel … | incertain | ici | inchangé : bouclage au bord de la RAM non documenté — `saturn_scsp_sound.c:188` ; ST-077 §1, figure 1.3 |
| SCSP-02a | Tables de temps d’enveloppe EG présentées comme documentées / … | incertain | ici | inchangé : le manuel ne donne pas de table de temps — `saturn_scsp_sound.c:48` ; ST-077 p. 41-43 |
| SCSP-02b | Changement de KRS/OCT pendant une enveloppe non testé | incertain | ici | inchangé : écriture en cours d’enveloppe non documentée — `saturn_scsp_sound.c:550` ; ST-077 p. 42-43 |
| SCSP-04a | mdec_ct « non initialisé, décrémente indéfiniment » | réfuté | ici | `saturn_scsp_dsp.c:9` ; ST-077 §5.2 |
| SCSP-04b | TEMP/MEMS/MIXS non exposés par les ports hôte $100C00-$100EBF | confirmé | ici | écarté : les pilotes DSP écrivent COEF, MADRS et MPRO, pas TEMP ni MEMS |
| SCSP-05a | Saturation de MIXS alors que le manuel dit « aucune protection de … | confirmé | ici | écarté : le manuel interdit de dépasser 0 dB : seul un programme fautif voit la différence |
| SCSP-05b | Arrondi/division entière de MIXS « approximatif » | incertain | ici | inchangé : arrondi non documenté — `saturn_scsp_dsp.c:22` ; ST-077 tableaux 4.25-4.26 |
| SCSP-05c | Décodage ISEL/IMXL décalé d’un bit (DÉFAUT OMIS PAR L’AUDIT, qui … | confirmé | ici | corrigé (m0boy `ac287b65`, `test_saturn_scsp_dsp`, memscan `2df634cf`) |
| SCSP-05d | DAC18B ignoré (sortie toujours 16 bits) | sans objet | ici | `saturn_m68k.c:363` ; ST-077 p. 88 |
| SCSP-05e | MEM4MB ignoré (RAM son toujours 512 Kio) | sans objet | ici | `saturn_m68k.c:7` ; ST-077 p. 5 |
| SCSP-06a | Interruption de timer levée au débordement FF→00 au lieu de … | réfuté | ici | ST-077 tableau 4.36 : temps le plus long 5,805 ms = 256 échantillons, ce que fait le code ; la formule 255-TIM du texte contredit ce tableau |
| SCSP-06b | « TIMA=FF donnerait 256 échantillons au lieu d'un seul » | réfuté | ici | `saturn_m68k.c:462` ; ST-077 tableau 4.37 |
| SCSP-06c | Les registres write-only renvoient la valeur écrite au lieu de 0 | confirmé | ici | écarté : les pilotes ne relisent pas les registres en écriture seule |
| SCSP-07a | Repli des sources d'interruption 8-10 sur le niveau de la source 7 … | réfuté | ici | `saturn_m68k.c:142` ; ST-077 figure 4.65 |
| SCSP-07b | Bit d'interruption MIDI (pending bit 9) jamais généré | confirmé | ici | écarté : aucune liaison MIDI câblée sur la console — `saturn_m68k.c:142` ; ST-077 §4.4 (MIDI) |
| SCSP-07c | Écriture de MCIPD bit 5 par le 68000 cassée (DÉFAUT OMIS PAR L’AUDIT) | réfuté | ici | le bit 5 est dans l’octet bas (`$42D`), que le code traite |
| SCSP-07d | Écritures SH-2 des registres d'interruption SCSP non filtrées … | confirmé | ici | corrigé (m0boy `1d1490da`, `test_saturn_fidelity` `scsp-interrupt-bits`) |
| SCSP-08a | MIDI (MIBUF/MOBUF, drapeaux, liaison 31,25 kbit/s) absent | confirmé | ici | écarté : idem — `saturn_m68k.c:142` ; ST-077 (MIBUF, MOBUF) |
| SCSP-09a | DMA interne du SCSP absent (DGATE/DDIR/DEXE/DMEA/DRGA/DTLG, … | confirmé | ici | corrigé (m0boy `1d1490da`, `test_saturn_fidelity` `scsp-dma`) |
| SCSP-10a | MVOL linéaire 0-15 (la doc ne tabule pas la courbe) | incertain | ici | inchangé : le manuel ne donne pas la loi de MVOL — `saturn_m68k.c:363` ; ST-077 p. 88 |
| 68000-01a | Exception 2 (bus error / access fault) jamais produite | confirmé | ici | écarté : seul un pilote son fautif lève l’exception — `saturn_m68k.c:37` ; M68000PRM annexe B |
| 68000-01b | Exception 3 (address error) jamais produite, aucun contrôle … | confirmé | ici | écarté : idem (adresse impaire) — `saturn_m68k_cpu.h:79` ; M68000PRM annexe B |
| 68000-01c | Exception 8 (privilege violation) jamais produite : instructions … | confirmé | ici | écarté : idem (instruction privilégiée en mode utilisateur) — `saturn_m68k.c:164` ; M68000PRM §6 |
| 68000-01d | Exception 9 (trace) jamais produite malgré le bit T conservé | confirmé | ici | écarté : mode trace, mise au point — `saturn_m68k.c:164` ; M68000PRM §6 |
| 68000-01e | Préchargement d'instructions non modélisé | sans objet | ici | `saturn_m68k.c:37` ; ST-065 p. 41 |
| 68000-02a | Table des temps d'instruction « non vérifiable exhaustivement », … | incertain | ici | inchangé : document absent ici ; temps épinglés par test — `m68k_time.h:1` ; MC68000 User’s Manual §8 (absent des docs) |
| 68000-02b | Corrections Saturnus explicites (JSR (d16,PC)/RTS) hors manuel | incertain | ici | inchangé : correction calée sur une référence — `m68k_interp.h:233` ; aucun |
| 68000-03 | Boucles d'attente 68000 avancées par laps entiers (non vérifiable … | sans objet | ici | `m68k_wait.h:27` ; aucun |
| 68000-04a | $080000-$0FFFFF aliasé sur la RAM son au lieu de la zone interdite | confirmé | ici | écarté : `$80000`-`$FFFFF` « non installé », seul un accès fautif voit le miroir — `saturn_m68k.c:7` ; ST-077 figure 1.3 |
| 68000-04b | Fenêtre de registres SCSP élargie à $100000-$100FFF au lieu de … | confirmé | ici | écarté : idem, au-delà de `$100EE3` — `saturn_m68k.c:44` ; ST-077 §4 (registres) |
| 68000-04c | Accès mot/long au dernier octet de la RAM qui « boucle » sur $000000 | sans objet | ici | `saturn_m68k_cpu.h:22` ; ST-077 figure 1.3 |
| 68000-05a | Modèle de bus 6 cycles lecture / 4 écriture issu de Saturnus | sans objet | ici | `saturn_m68k_cpu.h:17` ; ST-077 p. 10 |
| 68000-05b | Contention RAM 68EC000/SCSP (demi-vitesse à charge SCSP) non modélisée | confirmé | ici | écarté : contention : touche les temps, sans mesure (modèle calé sur une référence) |
| 68000-05c | Temps d'accès aux registres SCSP depuis le 68K non modélisés | incertain | ici | inchangé : attente côté 68000 non documentée — `saturn_m68k_cpu.h:17` ; ST-077 §3.1 |
| 68000-06a-1 | « La SCSP n'est pas réinitialisée (registres à zéro, ~30 µs) par … | réfuté | ici | `saturn_m68k.c:261` ; ST-169 p. 25-26 |
| 68000-06a-2 | Durée de SNDON/SNDOFF : 92 horloges SMPC (~23 µs) au lieu du … | confirmé | ici | écarté : écart de 7 µs, délai SMPC calé sur une mesure |
| 68000-06a-3 | D0-D7/A0-A6 non remis à zéro par SNDON | sans objet | ici | `saturn_m68k.c:261` ; M68000PRM (reset) |
| 68000-07a | TAS accepté et exécuté malgré la restriction ST-TECH-51 | confirmé | ici | écarté : restriction pour les développeurs, aucun pilote valide n’emploie TAS — `m68k_interp.h:331` ; ST-TECH-51 |
| 68000-07b | RESET : restriction acceptée, et « NOP de 4 cycles » (erreur de … | confirmé | ici | écarté : RESET interdit sur la console — `m68k_time.h:152` ; M68000PRM (RESET) |
| 68000-07c | « RESET est un NOP de 4 cycles » (erreur de l'audit) | réfuté | ici | `m68k_time.h:152` ; M68000PRM (RESET) |
| 68000-08a | Niveau d'interruption 7 traité comme un niveau ordinaire (non pris … | incertain | ici | écarté : ST-077 réserve le niveau 7 aux outils de développement ; le manuel présent ne dit pas s’il est masquable — `m68k_ops.h:251` ; ST-077 tableau 1.2 ; M68000PRM §1.3 |
| 68000-08b | Interruptions : vecteur automatique, prise entre instructions, 44 … | réfuté | ici | la contre-vérification le décrit comme conforme — `m68k_ops.h:251` ; M68000PRM §6 |
| HLE-01a | Contenu de la zone de travail/tables « divergent » : observations … | sans objet | ici | `saturn_hle_mem.c:206` ; ST-162-R1 p. 1-2 |
| HLE-01b | Lectures BIOS non publiées : 0 + unknown_read ; saut vers une … | sans objet | ici | `saturn_hle_rom.c:60` ; ST-079B p. 6-8 |
| HLE-01c | Profils BIOS : 7 déclarés, variantes non validées, compteurs de … | incertain | ici | inchangé : pas de table par révision — `saturn_hle_profile.c:62` ; ST-079B p. 3 |
| HLE-02a | SYS_CHGSYSCK : durée 300 horloges / 3 trames (~50 ms) ou immédiate … | confirmé | ici | écarté : durée calée sur une mesure ; pas de preuve pour la changer |
| HLE-02b | SYS_CHGSYSCK : reset partiel incomplet (pas de standby maître/WDT, … | confirmé | ici | écarté : registres remis à zéro par le jeu après la bascule (ST-162) ; calé sur une mesure |
| HLE-02c | NMI au maître absent dans le chemin HLE de SYS_CHGSYSCK (DÉFAUT … | confirmé | ici | écarté : le service du BIOS consomme son propre NMI et rétablit le vecteur (ST-162) : inobservable |
| HLE-02d | SYS_PCLRMEM absent (pas de zone de 8 octets) | confirmé | ici | écarté : `SYS_PCLRMEM` peu utilisé |
| HLE-02e | Association « slot public 9 / $374 = SYS_PCLRMEM » (affirmation de … | réfuté | ici | `saturn_hle_core.c:27` ; ST-162-R1 p. 7, 13 |
| HLE-02f | Noms SYS_GETUINT/SYS_GETSINT inversés dans k_services (DÉFAUT … | confirmé | ici | écarté : libellé du journal seulement ; le service est choisi par l’adresse — `saturn_hle_core.c:72` ; ST-162-R1 (SYS_GETSINT, SYS_GETUINT) |
| HLE-03a | Boot complet synthétique : pas de logo SEGA SATURN ni de texte de … | confirmé | ici | écarté : écran de démarrage synthétique volontaire (aucun octet du BIOS) |
| HLE-03b | Durées 104/456/128 trames calées sur US 1.00a pour tous les profils | incertain | ici | inchangé : pas de mesure par révision — `saturn_hle_boot.c:270` ; ST-040 p. 24 |
| HLE-03c | Pas de lecteur CD/Multiplayer, pas de réglage d' heure ni de menus … | confirmé | ici | écarté : lecteur CD du BIOS hors champ ; le vrai BIOS reste utilisable |
| HLE-04a | Services disque : code de sécurité/licence supposé bon, pas de … | confirmé | ici | écarté : nul pour les disques du commerce valides |
| HLE-04b | Contrôle de zone : un seul caractère dans 10 octets, pas de … | confirmé | ici | écarté : plus permissif pour les seuls disques d’une autre zone — `saturn_hle_cd.c:234` ; ST-040 §1 (area code) |
| HLE-04c | « Lecture de l'IP limitée aux 16 secteurs de tête et au premier … | réfuté | ici | `saturn_hle_cd.c:83` ; ST-040 p. 24-29 |
| HLE-04d | « Temps de réponse = observations mesurées (cd_wait 256 cyc […]» | réfuté | ici | `saturn_hle_cd.c:217` ; ST-162 §3.3 |
| HLE-04e | SYS_CHKMPEG et MPEG_ROM répondent « absent » par défaut (présence … | sans objet | ici | `saturn_hle_cd.c:133` ; ST-162-R1 p. 7-13 |
| HLE-05a | Commandes son ST-166 absentes : 07 (tempo), 09 (MIDI), 0A/0B … | confirmé | ici | 0D corrigé (m0boy `f3a045dc`, `test_saturn_hle_services`, memscan `610aefc9`) ; 07, 09 à 0C, 85, 86, 8A écartées : les jeux chargent leur propre pilote son |
| HLE-05b | 06 et 10 traités comme « tout arrêter » | confirmé | ici | écarté : 06 : fondu de sortie approché par un arrêt (ST-081) ; pilote du BIOS non utilisé par les jeux |
| HLE-05c | Moteur de synthèse HLE synthétique (timbres/enchaînement différents … | confirmé | ici | écarté : aucun code du pilote Sega ; les jeux chargent le leur |
| HLE-06a | PER_* / PER_SMPC_* (System Library SMPC I/F) non servis dans … | incertain | ici | inchangé : aucun document ne donne d’adresse BIOS à ces fonctions de bibliothèque — `saturn_hle_core.c:55` ; ST-162-R1 p. 33-37 |
| HLE-06b | $0007D600 : fonctions nommées PER_Init/PER_Entry mais implémentant … | confirmé | ici | écarté : libellé ; le service fait `BUP_Init` — `saturn_hle_core.c:55` ; ST-162-R1 p. 43 |
| HLE-06c | Affirmation « PER_Init réaffecté à l’initialisation BUP » | incertain | ici | inchangé : adresse de `PER_Init` non documentée — `saturn_hle_bup.c:238` ; ST-162-R1 p. 35, 43 |
| BUP-01a | « Formatage systématique au reset donc BUP_UNFORMAT jamais renvoyé » | réfuté | ici | `saturn_nvram.c:22` ; ST-162-R1 p. 39-40 |
| BUP-01b | Comportement de $00190000-$001FFFFF non documenté | sans objet | ici | `saturn_bus.c:44` ; ST-097 p. 4 |
| BUP-01c | Pas de sauvegarde jeu sur disque/CD-R ; cartouche backup externe … | sans objet | ici | `saturn_nvram.c:78` ; ST-162-R1 p. 39-40 |
| BUP-01d | Cartouche de sauvegarde externe absente de la NVRAM | confirmé | ici | écarté : cartouche de sauvegarde en option (`DEEPEEL_SAT_CART=backup`), non persistée — `saturn_nvram.c:78` ; ST-162-R1 p. 40 |
| BUP-02a | Seule la mémoire interne (device 0) est servie ; pas de device 1/2, … | confirmé | ici | écarté : les services BUP ne servent que la mémoire interne ; un jeu y sauvegarde toujours — `saturn_hle_bup.c:215` ; ST-162-R1 p. 39-47 |
| BUP-02b | BUP_SelPart accepte n'importe quelle partition et renvoie toujours 0 | confirmé | ici | écarté : la mémoire interne n’a que la partition 0 — `saturn_hle_bup.c:215` ; ST-162-R1 p. 44 |
| BUP-02c | BUP_WRITE_PROTECT non géré | sans objet | ici | `saturn_hle_bup.c:225` ; ST-162-R1 p. 45-46 |
| BUP-02d | Valeurs numériques des codes d'erreur (2, 4, 5, 6, 7, 8) observées, … | sans objet | ici | `saturn_hle_bup.c:87` ; ST-162-R1 p. 45-47 |
| BUP-02e | Format de bloc (64 octets, 4 réservés, en-tête 30 octets, chaînage … | sans objet | ici | `saturn_hle_bup.c:10` ; ST-162-R1 p. 40-42 |
| CART-01a | Cartouche de sauvegarde CS1 optionnelle : adressage/ID $21 hors … | sans objet | ici | `saturn_bus.c:197` ; ST-162-R1 p. 39-40 |
| CART-01b | La cartouche de sauvegarde CS1 n'est ni intégrée à BUP_* (device 1) … | confirmé | ici | écarté : avec BUP-01d et BUP-02a — `saturn_bus.c:197` ; ST-162-R1 p. 40 |
| CART-02a | Extended RAM Cartridge : pas de mode 8 Mbit (ID $5Ah), seulement 32 … | confirmé | ici | corrigé avec MEM-04a ; la mise à l’écart précédente (« un jeu qui accepte 1 Mio accepte 4 Mio ») n’était pas établie, ST-TECH-47 §5 prévoit le contraire |
| CART-02b | Pas de vérification de l'écriture d'initialisation à $257EFFFE | sans objet | ici | `saturn_bus.c:251` ; ST-TECH-47 §4 |
| CART-02c | Registres A-bus ASR0/AREF non appliqués ; vitesse carte ≈ WRAM au … | confirmé | ici | écarté : attentes programmables des cartouches mémoire, sans effet sur les données ; accès plus rapide, aucun jeu du commerce identifié n’en dépend — `saturn_devices.c:1833` ; ST-097 §3.6 |
| CART-02d | Restrictions DMA/burst de la RAM cart : « écritures SCU DMA … | réfuté | ici | `saturn_devices.c:322` ; ST-TECH-47 §7 ; ST-210 n° 1 |
| CART-02e | Division DRAM0/DRAM1 non distincte | sans objet | ici | `saturn_bus.c:42` ; ST-TECH-47 §3 |
| CART-03a | Cartouche de données ROM CS0 ($02000000/cache $22000000) absente : … | confirmé | ici | corrigé avec MEM-01a (`test_saturn_fidelity` `cart-rom`) ; ST-TECH-46 §1, §6 |
| CART-03b | « Code périphérique W dans l'ID système du disque non vérifié par … | réfuté | ici | `saturn_hle_cd.c:234` ; ST-TECH-46 §1.3 |
| 12-01a | Fréquence maître NTSC : l'audit annonce « 28,6364 exact, 26,85 au … | confirmé | ici | écarté : 0,3 % sur les compteurs en cycles absolus ; lignes de 1708 et 1820 cycles calées sur une référence — `saturn_devices.c:14` ; ST-169 p. 3 ; ST-013 p. 37 |
| 12-01b | PAL non ralentie : mêmes 1708/1820 cycles par ligne qu’en NTSC, pas … | confirmé | ici | corrigé (m0boy `a20b630f`, `test_saturn_fidelity` `pal-clock`, memscan `1bdafdad`) |
| 12-01c | Affirmation « 640 (010, bit0=0) reste à 1708 cycles alors que … | réfuté | ici | `saturn_devices.c:14` ; ST-013 p. 37 |
| 12-01d | Valeurs 427/455 points et bordures : origine Saturnus, non … | sans objet | ici | `saturn_devices.c:14` ; ST-058 §2 |
| 12-02a | ODD (TVSTAT bit 1) figé à 1, pas de bascule de champ en entrelacement | confirmé | ici | corrigé (m0boy `52d499aa`, `test_saturn_fidelity` `odd-field`, memscan `5fe6bc34`) |
| 12-02b | EXLTFG et EXSYFG absents | confirmé | ici | écarté : verrou et synchronisation externes (pistolet, capture), sans source modélisée — `saturn_devices.c:71` ; ST-058 §2 (EXTEN) |
| 12-02c | « HCNT plafonné à 320/352 points sans distinction 640/704 » | confirmé | ici | corrigé (`saturn_hblank`) : la réfutation était fausse ; en 320/352 points HCNT porte le point en HCT9-HCT1 (valeur double, HCT0 invalide), en 640/704 le point haute résolution en HCT9-HCT0. Modes moniteur 31 kHz non modélisés. VCNT inchangé : le tableau 2.4 le décale aussi hors double densité, ce que ne font ni Mednafen ni Ymir (établis sur matériel) ; sans console, on garde leur lecture — `saturn_devices.c:71` ; ST-058 tableaux 2.3 et 2.4 (p. 24) |
| 12-02d | « Ligne VBlank pour 256 lignes NTSC non pertinente (mode PAL) » | sans objet | ici | `saturn_devices.c:35` ; ST-058 p. 17 |
| 12-02e | Option SATURN_HBLANK_EVERY_LINE (HBlank sur les 263 lignes) | sans objet | ici | `saturn_devices.c:56` ; ST-097 §2.2 |
| 12-02f | Bordures exactes en double densité/PAL reprises de Saturnus, non … | incertain | ici | inchangé : lignes de bordure non données — `saturn_devices.c:45` ; ST-058 §2.3 |
| 12-03a | Durée de CKCHG/SYS_CHGSYSCK : ~50 ms (3 VBlank) au lieu de 100-110 ms | confirmé | ici | écarté : durée calée sur une mesure |
| 12-03b | Reset partiel incomplet : pas de standby maître/WDT, pas de reset … | confirmé | ici | écarté : calé sur une mesure ; les jeux réinitialisent les timers après la bascule |
| 12-03c | Reset VDP1 DRAM/VRAM, VDP2 complet et SCSP absent lors de la bascule | confirmé | ici | écarté : les jeux rechargent VRAM et registres après la bascule (ST-162) |
| 12-03d | NMI au maître « vérifié par le test clock_change » : faux pour le … | confirmé | ici | écarté : voir HLE-02c |
| 12-03e | Le HLE ne change pas réellement la fréquence PAL | confirmé | ici | corrigé avec 12-01b |
| 12-04a | « Largeur HRESO fausse à 352/640 » (renvoi §2) et « largeur/640 … | réfuté | ici | `saturn_vdp.c:1933` ; ST-058 p. 18 |
| 12-04b | Couche de présentation (suréchantillonnage, marges 16:9, filtres, … | sans objet | ici | `saturn_vdp.c:1925` ; sans objet matériel |
| 12-04c | « Rendu partiel (les statuts §1/§2 s'appliquent) » | sans objet | ici | `saturn_vdp.c:1925` ; sans objet matériel |
| 12-04d | Entrelacement simple densité (LSMD=10) traité comme non entrelacé ; … | confirmé | ici | ODD corrigé (12-02a) ; simple densité écartée : image identique sur les deux champs |
| 12-04e | « Double densité dessinée sur 448/512 lignes » (oubli de 480) | réfuté | ici | `saturn_vdp.c:1933` ; ST-058 tableau 2.1 |
| 13-01 | VDP1 : crédit 263 cycles, coûts par pixel/ligne/commande, … | sans objet | ici | `saturn_vdp.c:1002` ; ST-013 §4 |
| 13-02 | VDP2/synchro : 427/455 points, bordures VBlank/HBlank, échange au … | sans objet | ici | `saturn_devices.c:14` ; ST-058 §2 |
| 13-03 | SCU : latch d'interruption Saturnus (SAT_SCU_LATCH=1), timings … | sans objet | ici | `saturn_devices.c:164` ; ST-097 §2.2 |
| 13-04 | SH-2 : coûts B-bus/on-chip/cache/profils SAT_COMPAT_PROFILE 0-3, … | sans objet | ici | `sh2.c:117` ; SH7604 §7, §8 |
| 13-05a | SCSP/68000 : « repli des sources 8-10 sur la source 7 (Saturnus) » … | réfuté | ici | `saturn_m68k.c:142` ; ST-077 figure 4.65 |
| 13-05b | Ratio d'horloge sonore (394240/420092) présenté comme « mesures … | réfuté | ici | `saturn_m68k.c:395` ; ST-169 p. 3 |
| 13-05c | Tranches de 64 cycles son (au lieu d'un cycle par cycle) | sans objet | ici | `saturn_m68k.c:398` ; ST-077 p. 21 |
| 13-05d | Tables d'enveloppe et de LFO « présentées comme mesures … | incertain | ici | inchangé : LFO conforme ; enveloppes sans table (SCSP-02a) — `saturn_scsp_sound.c:77` ; ST-077 p. 41-43, tableaux 4.21-4.24 |
| 13-05e | Table de temps d'instruction 68000 : choix du manuel MC68000 plutôt … | sans objet | ici | `m68k_time.h:1` ; MC68000 User’s Manual |
| 13-06a | SMPC : délais 92 horloges pour SNDON/SNDOFF/RESENAB/RESDISA, 3 … | confirmé | ici | écarté : délai calé sur une mesure |
| 13-06b | SMPC : timings INTBACK à 4 MHz, scan optimisé 5000 horloges avant … | sans objet | ici | `saturn_devices.c:1135` ; ST-162-R1 p. 21 |
| 13-07 | Bloc CD : horloges 11,2896/28,63636, rapport 187065, secteur 75264, … | sans objet | ici | `saturn_cd.c:314` ; ST-162 §3.3 |
| 13-08 | Sauvegarde interne : mux paire/impaire + formatage au reset, … | confirmé | ici | écarté : doublon de BUP-01d et CART-01b |
| 13-09 | BIOS HLE : zone de travail/valeurs observées US 1.00a, tables de … | sans objet | ici | `saturn_hle_mem.c:206` ; ST-162-R1, ST-079B |
| 13-10 | Rendu VDP2 logiciel volontairement simplifié (pas d'ombres, … | confirmé | ici | corrigé (§2 : V2-1 à V2-5, puis gradation, RBG1 et coefficients, m0boy `4d0b3cbd`) |
| 13-11 | HLE : boot synthétique, commandes son manquantes + moteur de … | confirmé | ici | écarté : doublon de HLE-03a, 03c, 05a, 05c |
| 13-12 | Horloge PAL non ralentie (mêmes cycles/ligne qu'en NTSC, pas de … | confirmé | ici | corrigé avec 12-01b |
| 13-13 | Cartes/cartouches non modélisées : ROM CS0 absente, mode 8 Mbit … | confirmé | ici | ROM CS0 corrigée avec CART-03a, mode 8 Mbit avec CART-02a |
| 13-14 | Présentation vidéo … | sans objet | ici | `saturn_vdp.c:1925` ; sans objet matériel |
| 13-15 | Performances et confort (SATURN_OVERCLOCK/PORT_PACE, … | sans objet | ici | `saturn_cd.c:51` ; sans objet matériel |
| 13-16 | Diagnostics (DEEPEEL_SAT_*, DEEPEEL_HLELOG, SATURN_DEVICE_PROFILE, … | sans objet | ici | `saturn_devices.c:697` ; sans objet matériel |
