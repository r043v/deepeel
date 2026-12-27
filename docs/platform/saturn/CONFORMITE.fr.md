# Saturn : écarts vérifiés et plan de mise en conformité

Suite de `FIDELITE.fr.md` (audit du 27/12/2026). Ce document ne retient que ce qui a été **revérifié** : ligne de code et
manuel Sega. Code de référence : m0boy `targets/saturn`.

**État : VDP1 et VDP2 revérifiés. SH-2, bus, SCU, SMPC et bloc CD : défauts d'impact moyen ou élevé rejugés (§3).
SCSP, 68000, HLE, sauvegarde et horloges : pas encore rejugés.**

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
mosaïque). Restent hors du rendu logiciel : gradation, `RBG1`, tables de coefficients. Films de référence non rejoués.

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
identique, seuls les deux octets d'ICR diffèrent dans l'état. **Le portage natif n'a pas été reconstruit : ses films ne
sont pas vérifiés.**

Restent de ces postes : facteur DMA 5 (Sound Request, il faut mémoriser le front), sources A-bus ROM et dummy.

### Confirmés, non corrigés

| N° | Écart | Pourquoi pas maintenant |
|----|-------|-------------------------|
| SH2-04a | SH-2 esclave sans interruptions HBlank (IRL2, vecteur 65) ni VBlank (IRL6, vecteur 67) | `Sattechs.txt` §2.3 : signaux à niveau, sans restriction de masque. Change l'ordonnancement de l'esclave (interprète et portage) et le HLE ne pose pas ces vecteurs : à faire avec les films des deux rendus |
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
