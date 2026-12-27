# Saturn : écarts vérifiés et plan de mise en conformité

Suite de `FIDELITE.fr.md` (audit du 27/12/2026). Ce document ne retient que ce qui a été **revérifié** : ligne de code et
manuel Sega. Code de référence : m0boy `targets/saturn`.

**État : chaque écart a une ligne : VDP1 et VDP2 aux §1 et §2, les autres au §5. Restent les écarts « à faire ».**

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
| V1-6 : `TVMR` rotation 16/8 et HDTV | confirmé | à faire : mode rare, aucun film de référence ne l'emploie, effort élevé |
| Sprite à point de zoom en `W+1`, `ENDR`, reprise par `COPR`, temps par commande | incertain | inchangé (voir §1) |
| Effacement VDP1 en 8 bits et en double entrelacement, commandes 7 et 11 | réfuté | voir §1 |
| Manches de personnages hachées (§1.9 de l'audit) | incertain | modes 6 et 7 corrigés (V1-2) ; le symptôme n'a pas été revu en jeu |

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

Contrôle : les 39 essais `saturn*` passent hors Vulkan (`test_saturn_vulkan` ne compile pas sur les têtes actuelles,
indépendamment de ces corrections). Film NiGHTS rejoué par l'hôte interprète (12 000 trames, HLE et BIOS) : horloge
identique, seuls les deux octets d'ICR diffèrent dans l'état. Le portage natif, non reconstruit alors, l'a été
ensuite (voir ci-dessous).

Restent de ces postes : facteur DMA 5 (Sound Request, il faut mémoriser le front), sources A-bus ROM et dummy.

**SH2-04a corrigé ensuite** (m0boy `968b1d4d`, essai `slave-blank`) : HBlank (IRL2, vecteur 65) et VBlank (IRL6,
vecteur 67) de l'esclave, masqués par son seul SR ; le HLE pose un `rte` à ces deux vecteurs de l'esclave. Les signaux à
niveau sont approchés par une demande par période de blanking.

### Confirmés, non corrigés

| N° | Écart | Pourquoi pas maintenant |
|----|-------|-------------------------|
| SH2-04d | Instruction illégale : arrêt au lieu du vecteur 4 (manuel SH7604 §4.5.4) | l'arrêt termine les chemins forcés de l'exploration ; il faut séparer lecture et exploration, et poser le vecteur en HLE |
| SCU-04a | Timer 0 compté depuis le début de trame et non depuis VBlank OUT | ST-210 n° 30 le confirme. Mais le modèle émet lui-même les HBlank sur les lignes 1 à 224 alors que VBlank OUT est à la ligne 8 : à corriger ensemble, touche les temps |
| SCU-04b | Timer 1 : ni T1S ni décompte à 7 MHz | ST-210 n° 31. Touche les temps |
| SCU-05a | ASR0, ASR1, AREF jamais appliqués | touche les temps, aucune mesure |
| CD-06b | Seek immédiat, sans état SEEK | touche les temps ; modèle calé sur Saturnus |
| SMPC-03a | `SYSRES` absent | reset général à concevoir (HLE et BIOS) |
| SMPC-06a, 06b | Souris, clavier, autres manettes, multitap | fonctions à ajouter, format des films compris |
| MEM-01a | Cartouche ROM de données | fonction à ajouter (image de cartouche) |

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
La colonne « Jugé » dit d'où vient le verdict : **ici** (code et manuel relus) ou **contre-v.** (repris de la
contre-vérification, non revérifié : relire le code avant d'agir).

| N° | Écart | Verdict | Jugé | Suite |
|----|-------|---------|------|-------|
| SH2-01a | Saturation MAC.L en débordement négatif « suspecte » (audit : à … | réfuté | contre-v. | — |
| SH2-01b | Erreur d'adresse sur accès non aligné : PC sauvegardé = instruction … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `address-error`) |
| SH2-01c | Masque d'interruption I3-I0 modifié à 0xF lors de l'erreur d'adresse | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-01d | Erreur d'adresse DMAC : arrêt du CPU au lieu du vecteur 10 / bit AE | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-02a | Pipeline SH7604 5 étages remplacé par un modèle d'états + bus | sans objet | contre-v. | — |
| SH2-02b | Réponse aux interruptions : 5 états et capture pipeline « approchés » | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SH2-03a | Le fetch d'instruction n'utilise pas le cache ; ID sans effet ; … | confirmé | ici | écarté : cache d’instructions : touche les temps, sans mesure (modèle calé sur une référence) |
| SH2-03b | Fenêtres directes du cache : alias de régions réservées acceptés … | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-04a | IRL3-0 / ICR non modélisés, y compris les interruptions … | confirmé | ici | corrigé (m0boy `968b1d4d`, `test_saturn_fidelity` `slave-blank`, memscan `a97c65d1`) |
| SH2-04b | Niveau/vecteur SCI et DIVU non décodés (IPRA bits 15-12, IPRB bits … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-04c | Vecteur d'interruption compare-match BSC absent | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-04d | Instruction illégale (vecteur 4) : arrêt du CPU au lieu de … | confirmé | ici | à faire : §3 |
| SH2-04e | Instruction illégale dans un slot / instruction de branche dans un … | confirmé | ici | à faire : même chantier que SH2-04d (exceptions du SH-2) |
| SH2-04f | Fetch sur adresse impaire ou depuis l'espace on-chip : arrêt au … | confirmé | ici | à faire : même chantier que SH2-04d |
| SH2-04g | Reset manuel non distingué (BSC/UBC/FMR à conserver) | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-04h | VBR initialisé à 0x06000000 (WRAM) au reset au lieu de 0x00000000 | confirmé | ici | écarté : le BIOS réel repose VBR avant le jeu ; le HLE pose sa table en WRAM |
| SH2-05a | Interruption de débordement DIVU (OVFI) jamais levée | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-05b | Résultat de débordement avec OVFIE=1 : algorithme divu64_partial … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SH2-05c | Cas INT_MIN / -1 et quotient 2^31 : pas de débordement ni … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-05d | Timings DIVU « conformes » : 39 cycles / 6 cycles (débordement) | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SH2-06a | Mode de requête ignoré : DREQ externe et requête SCI ne bloquent … | confirmé | ici | écarté : aucune source DREQ ni SCI modélisée ; les jeux connus sont en requête automatique |
| SH2-06b | Mode single address (TA=1) non modélisé | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-06c | Mode burst (TB=1) non modélisé | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| SH2-06d | Priorité round-robin (DMAOR.PR=1) non modélisée | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-06e | NMIF/AE non modélisés (NMI ne pose pas NMIF ; erreur DMA ne pose … | confirmé | ici | écarté : n’intervient que sur une erreur de programmation DMA ou un NMI pendant un DMA |
| SH2-07a | Horloge externe (CKS=3) non comptée | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-07b | Sorties OLVLA/OLVLB (FTOA/FTOB) non modélisées | sans objet | contre-v. | — |
| SH2-07c | IEDG ignoré / capture sur écriture MINIT-SINIT et non sur front FTI | sans objet | contre-v. | — |
| SH2-07d | Capture d'entrée : la valeur FRC n'est jamais copiée dans ICR … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `input-capture`) |
| SH2-07e | FTCSR : les drapeaux ICF/OCFA/OCFB/OVF peuvent être écrits à 1 par … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-07f | OCR A/B : lecture après changement d'OCRS renvoie l'ancien OCR (pas … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-07g | Accès 16 bits FRC/OCR non décomposé en deux octets TEMP au niveau bus | réfuté | contre-v. | — |
| SH2-08a | Mode watchdog (reset interne/WDTOVF) non modélisé | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-08b | RSTCSR ($FFFFFE83) non implémenté (WOVF/RSTE/RSTS, clés d'écriture, … | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-08c | OVF ne serait pas effacé par lecture puis écriture 0 | réfuté | contre-v. | — |
| SH2-08d | Valeurs de reset WDT fausses et bits réservés WTCSR (4-3) effacés … | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-08e | OVF posé aussi en mode watchdog, contrairement à la doc | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-09a | MCR/RTCSR/RTCNT/RTCOR absents ; refresh DRAM/SDRAM/pSRAM et modes … | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-09b | WCR/BCR2 : largeurs de bus et wait states programmables non … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SH2-09c | Arbitrage SH7604 maître/esclave, bus release et WAIT externe non … | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-10a | Machine d'émission/réception SCI absente (seuls les registres sont … | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-11a | User Break Controller absent | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-12a | SBYCR jamais lu : SLEEP entre toujours en sleep, jamais en standby | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-12b | Module standby (MSTP4-0 de SBYCR) non implémenté | confirmé | contre-v. | écarté : impact faible ou nul |
| SH2-12c | Réveil du sleep sur erreur d'adresse DMA absent | confirmé | contre-v. | écarté : impact faible ou nul |
| MEM-01a | Cartouche de données ROM sur A-bus CS0 ($02000000 / $22000000) absente | confirmé | ici | à faire : image de cartouche ROM à ajouter (KOF 95, Ultraman) |
| MEM-01b | Cartouche backup CS1 $04000000 (512 Kio, octets impairs, ID $21) … | sans objet | contre-v. | — |
| MEM-01c | Zone externe 1 $00190000-$001FFFFF non modélisée (lecture 0) | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| MEM-01d | Modem / NetLink absent | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| MEM-02a | Interface SMPC : seule l'interface registres existe ; ports directs … | confirmé | ici | écarté : nul pour les jeux qui passent par INTBACK (ST-TECH-42) |
| MEM-03a | Routage MINIT → FRT esclave, SINIT → FRT maître : l'audit se … | réfuté | contre-v. | — |
| MEM-04a | RAM cart : seul le mode 32 Mbit (4 Mio, ID $5C) existe ; mode 8 … | confirmé | ici | écarté : les jeux qui acceptent la carte 1 Mio acceptent la carte 4 Mio |
| MEM-04b | Écriture d'initialisation $257EFFFE (mot) ignorée | confirmé | contre-v. | écarté : impact faible ou nul |
| MEM-04c | SCU DMA refusé sur la RAM cart (source et destination) alors que la … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `dma-abus`) |
| MEM-04d | Dummy A-bus $05000000 : données non définies et ASR1 (bus … | confirmé | contre-v. | écarté : impact faible ou nul |
| MEM-06a | ASR0/ASR1/AREF (wait states programmables A-bus CS0/CS1/CS2, … | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| MEM-06b | Contention fine SH-2 / DMA / VDP sur le bus non modélisée | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| MEM-06c | « Contention entre les deux SH-2 non modélisée » : affirmation trop … | réfuté | contre-v. | — |
| MEM-06d | Coûts CS2/lecture CD figés à 16 cycles pour toute largeur de … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| MEM-07a | Codes de retour des zones ouvertes (CS0/CS1/CS2 non mappées $FF, … | sans objet | contre-v. | — |
| MEM-08a | Carte du profileur / abstraction deepeel : outil interne, pas un … | sans objet | contre-v. | — |
| SCU-01b | Direct/indirect : DxR/DxW ne sont jamais réécrits (RUP/WUP sans … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `dma-update`) |
| SCU-01c | Mode indirect : ordre des champs du descripteur inversé par rapport … | réfuté | ici | ST-210 n° 25 (§3) |
| SCU-01d | Indirect : table > 256 entrées sans code de fin tronquée … | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-01e | Sources/destinations autorisées trop restrictives : A-bus … | confirmé | ici | corrigé pour la RAM cart (§3, `dma-abus`) ; sources ROM et dummy : à faire avec la cartouche ROM |
| SCU-02a | Facteurs de démarrage Timer 0 (3), Timer 1 (4) et Sound Req (5) … | confirmé | ici | Timer 0 et 1 corrigés (§3, `test_saturn_fidelity` `dma-timer`) ; Sound Request à faire (mémoriser le front) |
| SCU-02b | DSTP $05FE0060 (DMA force-stop) sans effet | réfuté | ici | ST-210 n° 14 (§3) |
| SCU-02c | DSTA $05FE007C (DMA status) reste à 0, jamais calculé | réfuté | ici | ST-210 n° 13 (§3) |
| SCU-02d | Priorité des niveaux 2>1>0, préemption et standby (DxWT/DxBK) non … | confirmé | ici | écarté : touche les temps, sans mesure (modèle calé sur une référence) |
| SCU-03a | Interruptions : « Sound Req jamais levé » — RÉFUTÉ | réfuté | contre-v. | — |
| SCU-03b | Interruptions : « System Manager jamais levé » — RÉFUTÉ | réfuté | contre-v. | — |
| SCU-03c | Interruptions : PAD interrupt (source 8) jamais levé | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SCU-03d | Latch SCU (SAT_SCU_LATCH) vs simple bit de statut : écart … | sans objet | contre-v. | — |
| SCU-04a | Timer 0 : compteur simulé par k % frame_lines == T0C, référence de … | confirmé | ici | à faire : §3 |
| SCU-04b | Timer 1 : pas de décompte à 7 MHz, T1S ignoré, IRQ émise à chaque … | confirmé | ici | à faire : §3 |
| SCU-05a | A-bus : ASR0/ASR1/AREF stockés mais jamais appliqués aux accès … | confirmé | ici | à faire : §3 |
| SCU-05b | RSEL/VER : VER non renseigné (et écriture acceptée), RSEL non exploité | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-05c | AIACK / A-bus externe : pas de cycle d'acquittement, pas de … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SCU-06a | ALU : cas limites de débordement/saturation « non couverts par un … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCU-06b | « Destinations D1 0x8/0x9 ignorées » et « source D1 limitée » : pas … | réfuté | contre-v. | — |
| SCU-06c | « Conditions V/END non testées comme conditions » et « MVI dest … | réfuté | contre-v. | — |
| SCU-07a | DMA du DSP : temps de bus et priorité bus « approximatifs » … | sans objet | contre-v. | — |
| SCU-07b | DMA DSP : chargement de la RAM programme sans vérifier l'arrêt du DSP | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCU-07c | DMA DSP : adresses hors des trois classes (A-bus/B-bus/WRAM) … | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-07d | DMA DSP : compteur 0 provoque une boucle de 2^32 itérations (do { } … | confirmé | ici | corrigé (§3, `test_saturn_fidelity` `dsp-dma-zero`) |
| SCU-07e | DMA DSP : pas de lecture (externe→RAM) dépend de add_mode & 0x2 … | incertain | ici | voir §3 |
| SCU-08a | PPAF.LE (bit15) charge le PC même pendant l'exécution (doc : … | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-08b | PDA ($88, port d'adresse des données) accepté en écriture pendant … | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-08c | PR/EP (pause/reprise) agissent même quand EX=0, contrairement à la doc | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-08d | Interruption DSP / statut : lecture $80 efface V/END et IRQ ; … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCU-09a | AIACK / interruptions externes A-bus : voir SCU-05c (doublon §5.3) | confirmé | contre-v. | écarté : impact faible ou nul |
| SCU-09b | DSTP/DSTA, AREF/ASR, RSEL/VER : doublons de SCU-02b/02c/05a/05b | confirmé | ici | écarté : doublon de SCU-02b, 02c, 05a, 05b |
| SMPC-01a | MSHON $00 sans effet propre : pas un défaut | réfuté | contre-v. | — |
| SMPC-01b | Durées d'exécution des commandes : 300 cycles maître par défaut, 92 … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SMPC-02a | CDON $08 / CDOFF $09 absents : le bloc CD n'est jamais éteint/rallumé | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SMPC-03a | SYSRES $0D absent : pas de reset général | confirmé | ici | à faire : §3 |
| SMPC-03b | NMIREQ $18 absent : NMI au maître jamais délivré | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SMPC-03c | L'audit affirme que le HLE expose le bouton reset via … | réfuté | contre-v. | — |
| SMPC-03d | Reset matériel global absent (bouton reset / reset WDT / séquence … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SMPC-04a | CKCHG : durée 3 VBlank (~50 ms) au lieu de « 100 ms + » : écart … | sans objet | contre-v. | — |
| SMPC-04b | CKCHG : reset incomplet des LSI et VRAM conservée contrairement à … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| SMPC-05a | SETTIME/SETSMEM : format BCD, cold reset et persistance conformes | réfuté | contre-v. | — |
| SMPC-06a | INTBACK : seuls le pad digital (ID $02), le 3D pad (ID $16) et le … | confirmé | ici | à faire : §3 (périphériques à ajouter) |
| SMPC-06b | Port status figé $F1 (1 connecteur) : pas de multitap/6P/SEGA Tap … | confirmé | ici | à faire : §3 (multitap à ajouter) |
| SMPC-06c | INTBACK status : écrit un 17e octet OREG16 non documenté | confirmé | contre-v. | écarté : impact faible ou nul |
| SMPC-06d | OREG11 (CDRES) reste 0 en permanence | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SMPC-07a | Mode direct SH-2 des ports (DDR/PDR/IOSEL/EXLE, protocole série) … | confirmé | ici | écarté : nul pour les jeux qui passent par INTBACK (ST-TECH-42) |
| CD-01a | HIRQREQ : la doc a 14 bits utiles (0-10 + MPEG 11-13), le code 11 + … | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-01b | MPEGRGB et module MPEG absents | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-01c | « Port DATATRNS lisible seulement en flux » : pas un écart documenté | sans objet | contre-v. | — |
| CD-02a | DCHG (changement de disque / ouverture plateau) jamais généré hors … | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-02b | ECPY (fin de copie) jamais levé / commandes copie-déplacement absentes | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-02c | L'audit dit « DRDY sur … Read File » : inexact | réfuté | contre-v. | — |
| CD-03a | Modèle de seek Saturnus optionnel (référence films) : écart … | sans objet | contre-v. | — |
| CD-04a | « Variantes de statut courant/périodique/défaillant » : en réalité … | réfuté | contre-v. | — |
| CD-04b | Sous-code Q/RW absent : SCDQ posé périodiquement sans données … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| CD-05a | Initialisation $04 : ni ouverture/fermeture plateau, ni attente de … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| CD-05b | Set Sector Length $60 ignoré : toujours 2048 octets, Calculate … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| CD-06a | Play Disc : modes de répétition (CDC_PM_REP_*, répétition … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| CD-06b | Seek $11 : pas de délai/statut SEEK/BUSY, position sautée … | confirmé | ici | à faire : §3 |
| CD-06c | Scan $12 : statut PAUSE + PEND immédiats, aucun balayage réel, pas … | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-07a | Get Copy Error $67 renvoie toujours 0 : sans objet tant que copie … | sans objet | contre-v. | — |
| CD-07b | Get Sector Info $54 : l'audit affirme qu'il ne renvoie pas les … | réfuté | contre-v. | — |
| CD-08a | Lecture des filtres/connecteurs (Get Filter … | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-08b | Chaînage des filtres limité à 24 sauts (protection boucle infinie) | sans objet | contre-v. | — |
| CD-09a | ISO9660 : pas de multi-session (volume descriptor de la première … | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-09b | « Sous-répertoires imbriqués non lus au-delà de la table courante » … | réfuté | contre-v. | — |
| CD-09c | Buffer plein : le code reste en PLAY et pose BFUL sans passer en … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| CD-10a | Authentification $E0/$E1 : vérifie seulement le préfixe « SEGA … | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-11a | CD-XA : sous-code et ADPCM XA non décodés ; Form2 traité comme 2048 … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| CD-11b | Sous-code Q/RW : déjà couvert par CD-04b (doublon de §7.2) | confirmé | contre-v. | écarté : impact faible ou nul |
| CD-12a | Commandes et fonctions absentes listées au §7.2 : FAD search, … | incertain | ici | voir §3 |
| CD-13a | Test : l'audit dit « aucun test » pour les commandes absentes ; en … | confirmé | contre-v. | écarté : impact faible ou nul |
| SCSP-01a | La pile SOUS ($100600-$10067F) n'est pas exposée/relue dans les … | confirmé | ici | écarté : pile SOUS lue par les seuls outils de diagnostic |
| SCSP-01b | STWINH (bit SI) ignoré | confirmé | ici | écarté : STWINH rarement posé ; effet limité à la FM |
| SCSP-01c | « Débit exact de lecture à la limite de la RAM sonore » (partiel … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCSP-02a | Tables de temps d’enveloppe EG présentées comme documentées / … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCSP-02b | Changement de KRS/OCT pendant une enveloppe non testé | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCSP-04a | mdec_ct « non initialisé, décrémente indéfiniment » | réfuté | contre-v. | — |
| SCSP-04b | TEMP/MEMS/MIXS non exposés par les ports hôte $100C00-$100EBF | confirmé | ici | écarté : les pilotes DSP écrivent COEF, MADRS et MPRO, pas TEMP ni MEMS |
| SCSP-05a | Saturation de MIXS alors que le manuel dit « aucune protection de … | confirmé | ici | écarté : le manuel interdit de dépasser 0 dB : seul un programme fautif voit la différence |
| SCSP-05b | Arrondi/division entière de MIXS « approximatif » | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| SCSP-05c | Décodage ISEL/IMXL décalé d’un bit (DÉFAUT OMIS PAR L’AUDIT, qui … | confirmé | ici | corrigé (m0boy `ac287b65`, `test_saturn_scsp_dsp`, memscan `2df634cf`) |
| SCSP-05d | DAC18B ignoré (sortie toujours 16 bits) | sans objet | contre-v. | — |
| SCSP-05e | MEM4MB ignoré (RAM son toujours 512 Kio) | sans objet | contre-v. | — |
| SCSP-06a | Interruption de timer levée au débordement FF→00 au lieu de … | réfuté | ici | ST-077 tableau 4.36 : temps le plus long 5,805 ms = 256 échantillons, ce que fait le code ; la formule 255-TIM du texte contredit ce tableau |
| SCSP-06b | « TIMA=FF donnerait 256 échantillons au lieu d'un seul » | réfuté | contre-v. | — |
| SCSP-06c | Les registres write-only renvoient la valeur écrite au lieu de 0 | confirmé | ici | écarté : les pilotes ne relisent pas les registres en écriture seule |
| SCSP-07a | Repli des sources d'interruption 8-10 sur le niveau de la source 7 … | réfuté | contre-v. | — |
| SCSP-07b | Bit d'interruption MIDI (pending bit 9) jamais généré | confirmé | contre-v. | écarté : impact faible ou nul |
| SCSP-07c | Écriture de MCIPD bit 5 par le 68000 cassée (DÉFAUT OMIS PAR L’AUDIT) | réfuté | ici | le bit 5 est dans l’octet bas (`$42D`), que le code traite |
| SCSP-07d | Écritures SH-2 des registres d'interruption SCSP non filtrées … | confirmé | ici | corrigé (m0boy `1d1490da`, `test_saturn_fidelity` `scsp-interrupt-bits`) |
| SCSP-08a | MIDI (MIBUF/MOBUF, drapeaux, liaison 31,25 kbit/s) absent | confirmé | contre-v. | écarté : impact faible ou nul |
| SCSP-09a | DMA interne du SCSP absent (DGATE/DDIR/DEXE/DMEA/DRGA/DTLG, … | confirmé | ici | corrigé (m0boy `1d1490da`, `test_saturn_fidelity` `scsp-dma`) |
| SCSP-10a | MVOL linéaire 0-15 (la doc ne tabule pas la courbe) | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 68000-01a | Exception 2 (bus error / access fault) jamais produite | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-01b | Exception 3 (address error) jamais produite, aucun contrôle … | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-01c | Exception 8 (privilege violation) jamais produite : instructions … | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-01d | Exception 9 (trace) jamais produite malgré le bit T conservé | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-01e | Préchargement d'instructions non modélisé | sans objet | contre-v. | — |
| 68000-02a | Table des temps d'instruction « non vérifiable exhaustivement », … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 68000-02b | Corrections Saturnus explicites (JSR (d16,PC)/RTS) hors manuel | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 68000-03 | Boucles d'attente 68000 avancées par laps entiers (non vérifiable … | sans objet | contre-v. | — |
| 68000-04a | $080000-$0FFFFF aliasé sur la RAM son au lieu de la zone interdite | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-04b | Fenêtre de registres SCSP élargie à $100000-$100FFF au lieu de … | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-04c | Accès mot/long au dernier octet de la RAM qui « boucle » sur $000000 | sans objet | contre-v. | — |
| 68000-05a | Modèle de bus 6 cycles lecture / 4 écriture issu de Saturnus | sans objet | contre-v. | — |
| 68000-05b | Contention RAM 68EC000/SCSP (demi-vitesse à charge SCSP) non modélisée | confirmé | ici | écarté : contention : touche les temps, sans mesure (modèle calé sur une référence) |
| 68000-05c | Temps d'accès aux registres SCSP depuis le 68K non modélisés | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 68000-06a-1 | « La SCSP n'est pas réinitialisée (registres à zéro, ~30 µs) par … | réfuté | contre-v. | — |
| 68000-06a-2 | Durée de SNDON/SNDOFF : 92 horloges SMPC (~23 µs) au lieu du … | confirmé | ici | écarté : écart de 7 µs, délai SMPC calé sur une mesure |
| 68000-06a-3 | D0-D7/A0-A6 non remis à zéro par SNDON | sans objet | contre-v. | — |
| 68000-07a | TAS accepté et exécuté malgré la restriction ST-TECH-51 | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-07b | RESET : restriction acceptée, et « NOP de 4 cycles » (erreur de … | confirmé | contre-v. | écarté : impact faible ou nul |
| 68000-07c | « RESET est un NOP de 4 cycles » (erreur de l'audit) | réfuté | contre-v. | — |
| 68000-08a | Niveau d'interruption 7 traité comme un niveau ordinaire (non pris … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 68000-08b | Interruptions : vecteur automatique, prise entre instructions, 44 … | confirmé | contre-v. | écarté : impact faible ou nul |
| HLE-01a | Contenu de la zone de travail/tables « divergent » : observations … | sans objet | contre-v. | — |
| HLE-01b | Lectures BIOS non publiées : 0 + unknown_read ; saut vers une … | sans objet | contre-v. | — |
| HLE-01c | Profils BIOS : 7 déclarés, variantes non validées, compteurs de … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| HLE-02a | SYS_CHGSYSCK : durée 300 horloges / 3 trames (~50 ms) ou immédiate … | confirmé | ici | écarté : durée calée sur une mesure ; pas de preuve pour la changer |
| HLE-02b | SYS_CHGSYSCK : reset partiel incomplet (pas de standby maître/WDT, … | confirmé | ici | écarté : registres remis à zéro par le jeu après la bascule (ST-162) ; calé sur une mesure |
| HLE-02c | NMI au maître absent dans le chemin HLE de SYS_CHGSYSCK (DÉFAUT … | confirmé | ici | écarté : le service du BIOS consomme son propre NMI et rétablit le vecteur (ST-162) : inobservable |
| HLE-02d | SYS_PCLRMEM absent (pas de zone de 8 octets) | confirmé | ici | écarté : `SYS_PCLRMEM` peu utilisé |
| HLE-02e | Association « slot public 9 / $374 = SYS_PCLRMEM » (affirmation de … | réfuté | contre-v. | — |
| HLE-02f | Noms SYS_GETUINT/SYS_GETSINT inversés dans k_services (DÉFAUT … | confirmé | contre-v. | écarté : impact faible ou nul |
| HLE-03a | Boot complet synthétique : pas de logo SEGA SATURN ni de texte de … | confirmé | ici | écarté : écran de démarrage synthétique volontaire (aucun octet du BIOS) |
| HLE-03b | Durées 104/456/128 trames calées sur US 1.00a pour tous les profils | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| HLE-03c | Pas de lecteur CD/Multiplayer, pas de réglage d' heure ni de menus … | confirmé | ici | écarté : lecteur CD du BIOS hors champ ; le vrai BIOS reste utilisable |
| HLE-04a | Services disque : code de sécurité/licence supposé bon, pas de … | confirmé | ici | écarté : nul pour les disques du commerce valides |
| HLE-04b | Contrôle de zone : un seul caractère dans 10 octets, pas de … | confirmé | contre-v. | écarté : impact faible ou nul |
| HLE-04c | « Lecture de l'IP limitée aux 16 secteurs de tête et au premier … | réfuté | contre-v. | — |
| HLE-04d | « Temps de réponse = observations mesurées (cd_wait 256 cyc […]» | réfuté | contre-v. | — |
| HLE-04e | SYS_CHKMPEG et MPEG_ROM répondent « absent » par défaut (présence … | sans objet | contre-v. | — |
| HLE-05a | Commandes son ST-166 absentes : 07 (tempo), 09 (MIDI), 0A/0B … | confirmé | ici | 0D corrigé (m0boy `f3a045dc`, `test_saturn_hle_services`, memscan `610aefc9`) ; 07, 09 à 0C, 85, 86, 8A écartées : les jeux chargent leur propre pilote son |
| HLE-05b | 06 et 10 traités comme « tout arrêter » | confirmé | ici | écarté : 06 : fondu de sortie approché par un arrêt (ST-081) ; pilote du BIOS non utilisé par les jeux |
| HLE-05c | Moteur de synthèse HLE synthétique (timbres/enchaînement différents … | confirmé | ici | écarté : aucun code du pilote Sega ; les jeux chargent le leur |
| HLE-06a | PER_* / PER_SMPC_* (System Library SMPC I/F) non servis dans … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| HLE-06b | $0007D600 : fonctions nommées PER_Init/PER_Entry mais implémentant … | confirmé | contre-v. | écarté : impact faible ou nul |
| HLE-06c | Affirmation « PER_Init réaffecté à l’initialisation BUP » | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| BUP-01a | « Formatage systématique au reset donc BUP_UNFORMAT jamais renvoyé » | réfuté | contre-v. | — |
| BUP-01b | Comportement de $00190000-$001FFFFF non documenté | sans objet | contre-v. | — |
| BUP-01c | Pas de sauvegarde jeu sur disque/CD-R ; cartouche backup externe … | sans objet | contre-v. | — |
| BUP-01d | Cartouche de sauvegarde externe absente de la NVRAM | confirmé | contre-v. | écarté : impact faible ou nul |
| BUP-02a | Seule la mémoire interne (device 0) est servie ; pas de device 1/2, … | confirmé | contre-v. | à faire : impact conditionnel, aucun jeu identifié qui en dépende |
| BUP-02b | BUP_SelPart accepte n'importe quelle partition et renvoie toujours 0 | confirmé | contre-v. | écarté : impact faible ou nul |
| BUP-02c | BUP_WRITE_PROTECT non géré | sans objet | contre-v. | — |
| BUP-02d | Valeurs numériques des codes d'erreur (2, 4, 5, 6, 7, 8) observées, … | sans objet | contre-v. | — |
| BUP-02e | Format de bloc (64 octets, 4 réservés, en-tête 30 octets, chaînage … | sans objet | contre-v. | — |
| CART-01a | Cartouche de sauvegarde CS1 optionnelle : adressage/ID $21 hors … | sans objet | contre-v. | — |
| CART-01b | La cartouche de sauvegarde CS1 n'est ni intégrée à BUP_* (device 1) … | confirmé | contre-v. | écarté : impact faible ou nul |
| CART-02a | Extended RAM Cartridge : pas de mode 8 Mbit (ID $5Ah), seulement 32 … | confirmé | ici | écarté : les jeux qui acceptent la carte 1 Mio acceptent la carte 4 Mio |
| CART-02b | Pas de vérification de l'écriture d'initialisation à $257EFFFE | sans objet | contre-v. | — |
| CART-02c | Registres A-bus ASR0/AREF non appliqués ; vitesse carte ≈ WRAM au … | confirmé | ici | à faire : attentes A-bus (ASR0, AREF) sans mesure |
| CART-02d | Restrictions DMA/burst de la RAM cart : « écritures SCU DMA … | réfuté | contre-v. | — |
| CART-02e | Division DRAM0/DRAM1 non distincte | sans objet | contre-v. | — |
| CART-03a | Cartouche de données ROM CS0 ($02000000/cache $22000000) absente : … | confirmé | ici | à faire : image de cartouche ROM à ajouter (KOF 95, Ultraman) |
| CART-03b | « Code périphérique W dans l'ID système du disque non vérifié par … | réfuté | contre-v. | — |
| 12-01a | Fréquence maître NTSC : l'audit annonce « 28,6364 exact, 26,85 au … | confirmé | contre-v. | écarté : impact faible ou nul |
| 12-01b | PAL non ralentie : mêmes 1708/1820 cycles par ligne qu’en NTSC, pas … | confirmé | ici | corrigé (m0boy `a20b630f`, `test_saturn_fidelity` `pal-clock`, memscan `1bdafdad`) |
| 12-01c | Affirmation « 640 (010, bit0=0) reste à 1708 cycles alors que … | réfuté | contre-v. | — |
| 12-01d | Valeurs 427/455 points et bordures : origine Saturnus, non … | sans objet | contre-v. | — |
| 12-02a | ODD (TVSTAT bit 1) figé à 1, pas de bascule de champ en entrelacement | confirmé | ici | corrigé (m0boy `52d499aa`, `test_saturn_fidelity` `odd-field`, memscan `5fe6bc34`) |
| 12-02b | EXLTFG et EXSYFG absents | confirmé | contre-v. | écarté : impact faible ou nul |
| 12-02c | « HCNT plafonné à 320/352 points sans distinction 640/704 » | réfuté | contre-v. | — |
| 12-02d | « Ligne VBlank pour 256 lignes NTSC non pertinente (mode PAL) » | sans objet | contre-v. | — |
| 12-02e | Option SATURN_HBLANK_EVERY_LINE (HBlank sur les 263 lignes) | sans objet | contre-v. | — |
| 12-02f | Bordures exactes en double densité/PAL reprises de Saturnus, non … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 12-03a | Durée de CKCHG/SYS_CHGSYSCK : ~50 ms (3 VBlank) au lieu de 100-110 ms | confirmé | ici | écarté : durée calée sur une mesure |
| 12-03b | Reset partiel incomplet : pas de standby maître/WDT, pas de reset … | confirmé | ici | écarté : calé sur une mesure ; les jeux réinitialisent les timers après la bascule |
| 12-03c | Reset VDP1 DRAM/VRAM, VDP2 complet et SCSP absent lors de la bascule | confirmé | ici | écarté : les jeux rechargent VRAM et registres après la bascule (ST-162) |
| 12-03d | NMI au maître « vérifié par le test clock_change » : faux pour le … | confirmé | ici | écarté : voir HLE-02c |
| 12-03e | Le HLE ne change pas réellement la fréquence PAL | confirmé | ici | corrigé avec 12-01b |
| 12-04a | « Largeur HRESO fausse à 352/640 » (renvoi §2) et « largeur/640 … | réfuté | contre-v. | — |
| 12-04b | Couche de présentation (suréchantillonnage, marges 16:9, filtres, … | sans objet | contre-v. | — |
| 12-04c | « Rendu partiel (les statuts §1/§2 s'appliquent) » | sans objet | contre-v. | — |
| 12-04d | Entrelacement simple densité (LSMD=10) traité comme non entrelacé ; … | confirmé | ici | ODD corrigé (12-02a) ; simple densité écartée : image identique sur les deux champs |
| 12-04e | « Double densité dessinée sur 448/512 lignes » (oubli de 480) | réfuté | contre-v. | — |
| 13-01 | VDP1 : crédit 263 cycles, coûts par pixel/ligne/commande, … | sans objet | contre-v. | — |
| 13-02 | VDP2/synchro : 427/455 points, bordures VBlank/HBlank, échange au … | sans objet | contre-v. | — |
| 13-03 | SCU : latch d'interruption Saturnus (SAT_SCU_LATCH=1), timings … | sans objet | contre-v. | — |
| 13-04 | SH-2 : coûts B-bus/on-chip/cache/profils SAT_COMPAT_PROFILE 0-3, … | sans objet | contre-v. | — |
| 13-05a | SCSP/68000 : « repli des sources 8-10 sur la source 7 (Saturnus) » … | réfuté | contre-v. | — |
| 13-05b | Ratio d'horloge sonore (394240/420092) présenté comme « mesures … | réfuté | contre-v. | — |
| 13-05c | Tranches de 64 cycles son (au lieu d'un cycle par cycle) | sans objet | contre-v. | — |
| 13-05d | Tables d'enveloppe et de LFO « présentées comme mesures … | incertain | contre-v. | inchangé : ni manuel ni mesure ne tranche |
| 13-05e | Table de temps d'instruction 68000 : choix du manuel MC68000 plutôt … | sans objet | contre-v. | — |
| 13-06a | SMPC : délais 92 horloges pour SNDON/SNDOFF/RESENAB/RESDISA, 3 … | confirmé | ici | écarté : délai calé sur une mesure |
| 13-06b | SMPC : timings INTBACK à 4 MHz, scan optimisé 5000 horloges avant … | sans objet | contre-v. | — |
| 13-07 | Bloc CD : horloges 11,2896/28,63636, rapport 187065, secteur 75264, … | sans objet | contre-v. | — |
| 13-08 | Sauvegarde interne : mux paire/impaire + formatage au reset, … | confirmé | ici | écarté : doublon de BUP-01d et CART-01b |
| 13-09 | BIOS HLE : zone de travail/valeurs observées US 1.00a, tables de … | sans objet | contre-v. | — |
| 13-10 | Rendu VDP2 logiciel volontairement simplifié (pas d'ombres, … | confirmé | ici | corrigé (§2 : V2-1 à V2-5, puis gradation, RBG1 et coefficients, m0boy `4d0b3cbd`) |
| 13-11 | HLE : boot synthétique, commandes son manquantes + moteur de … | confirmé | ici | écarté : doublon de HLE-03a, 03c, 05a, 05c |
| 13-12 | Horloge PAL non ralentie (mêmes cycles/ligne qu'en NTSC, pas de … | confirmé | ici | corrigé avec 12-01b |
| 13-13 | Cartes/cartouches non modélisées : ROM CS0 absente, mode 8 Mbit … | confirmé | ici | à faire : voir CART-03a |
| 13-14 | Présentation vidéo … | sans objet | contre-v. | — |
| 13-15 | Performances et confort (SATURN_OVERCLOCK/PORT_PACE, … | sans objet | contre-v. | — |
| 13-16 | Diagnostics (DEEPEEL_SAT_*, DEEPEEL_HLELOG, SATURN_DEVICE_PROFILE, … | sans objet | contre-v. | — |
