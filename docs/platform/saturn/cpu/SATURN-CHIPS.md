# Saturn — inventaire et timing des autres CPU et puces

Suite de `docs/platform/saturn/cpu/SH2.md`, avec la même méthode : conserver le modèle matériel
par défaut, croiser trois oracles (Saturnus/BizHawk, Ymir, Yabause) et ne
sélectionner un profil de compatibilité que par un choix de construction valué.
Les nombres sur ROM réelle restent des observations de l'outil, pas des mesures
du matériel.

## Inventaire et état

| puce | modèle actuel | timing | oracles | état |
|---|---|---|---|---|
| **SH-2 ×2** (28,63636 MHz) | interpréteur + cache + bus partagé | table instruction par instruction, 4 profils | les trois | **fait** (`docs/platform/saturn/cpu/SH2.md`, `test_sh2_timing`) |
| **68000 son** (MC68EC000, 11,2896 MHz) | cœur Mega Drive (`md_full_cpu.c`) en bus externe | budget converti par `420/394` millièmes par cycle maître | les trois (cœurs 68k) | partiel : pas de table par opcode face aux oracles |
| **SCSP** (32 slots, 44,1 kHz) | registres, slots, timers A/B/C, interruptions | un échantillon toutes les **256** périodes 68k | Saturnus `scsp`, Ymir, Yabause | partiel : DSP interne SCSP non modélisé |
| **SCU DSP** (DSP 32 bits) | **non modélisé** : un programme lancé se termine aussitôt | aucun | Saturnus `scu.inc`, Ymir `scu_dsp.cpp`, Yabause | **absent** |
| **VDP1** | dessin atomique, fin de dessin différée | **16 250** cycles (mesuré) pour IRQ Draw End | Saturnus `vdp1.cpp` (16 cycles/fetch + pixels), Ymir, Yabause | partiel : durée fixe, pas par commande |
| **VDP2** | lignes issues de `TVMD.HRESO` | 1 708/1 820 cycles par ligne ; VBlank IN **424 060**, OUT **14 560** | Saturnus `vdp2.cpp`, Ymir, Yabause | aligné sur les IRQ mesurées |
| **SMPC** | commandes, INTBACK, SF, RTC | 92 cycles (RESENAB/RESDISA), 300 sinon, INTBACK `120 + 2×380` + ports | Saturnus `smpc.cpp` | partiel : automate complet non modélisé |
| **CD block** | commandes CR1..CR4, tampon 200 blocs, HIRQ | **64** cycles de dispatch, **190 909** cycles/secteur | Saturnus `cdb.cpp`, Ymir, Yabause | cadence et seeks fidèles ; chargeur en avance (voir `SYNC.fr.md`) |
| **SCU DMA / DMAC SH-2** | transferts minutés par unité | `dma_access_cost()` (source + destination) | les trois | partiel : priorités et vol de cycle non modélisés |
| **Bus / cache** | bus partagé, cache 4 voies 4 Kio | WRAM 7/4, ligne 7, on-chip +9 | Saturnus `ss.cpp`, Ymir | fait pour le SH-2 |

## Timing connu, par puce

### 68000 son

- horloge 11,2896 MHz dans les deux modes NTSC ; conversion depuis l'horloge
  maître en millièmes (`sound_clock_ratio` : 420 en 320/352 points, 394 en
  640/704) ;
- l'échantillon SCSP tombe toutes les 256 périodes 68k (`sample_acc`) ;
- les timers A/B/C comptent ces échantillons à travers leur prescaler
  `2^TACTL`, puis lèvent `SCIPD`/`MCIPD` (sources 6-8) ;
- l'interruption 5 est l'autre CPU.

### SCSP

- 32 slots, pas de pitch `1024 + (SA & 3)<<8 | SA_low`, décalé par
  l'octave ; bouclage par LSA/LEA ;
- un échantillon par 256 cycles, donc 44 100 Hz à 11,2896 MHz ;
- DSP interne (réverbération/effets) absent : à traiter avec le SCU DSP.

### SCU DSP

- **absent** : `$180080` bit 16 démarre puis termine immédiatement le
  programme (`saturn_devices.c`, « the DSP is not modelled ») ;
- les trois oracles en ont un interpréteur : Saturnus (`scu.inc`, DSP 32 bits),
  Ymir (`scu_dsp.cpp`), Yabause (`scu.c`/`scudsp.c`) ;
- travail : table instruction par instruction (opcode, cycles, drapeaux,
  transfert DMA), puis exécution réelle et comparaison des `MCIPD`.

### VDP1

- le dessin est atomique ; l'IRQ Draw End est différée de **16 250** cycles
  (phase mesurée de la référence) ;
- Saturnus calcule la durée depuis la liste de commandes (16 cycles par fetch
  de commande + écriture pixel) ; c'est la prochaine cible pour une durée par
  commande plutôt qu'une constante.

### VDP2

- longueur de ligne = `TVMD.HRESO` : 1 708 cycles (427 points) en 320/352,
  1 820 (455) en 640/704 ;
- VBlank IN à la fin de la bordure basse + 1 ligne (ligne 233 ou 241) ;
- VBlank OUT à la ligne 8 (phase ~14 560) ;
- pas de modèle du latch externe ni du retard de l'écran.

### SMPC

- dispatch : 92 cycles pour RESENAB/RESDISA, 300 sinon ;
- INTBACK : `120 + 2×380` cycles plus les ports (ID + six octets + en-tête) ;
- SF reste occupé jusqu'à la phase **388 268** (mesure Saturnus), une nouvelle
  commande annule l'échéance ;
- service événementiel opt-in (`DEEPEEL_SAT_SMPCEVENT`) ; automate complet
  (STAT, RESET, heures) non modélisé.

### CD block

- dispatch de commande : **64** cycles ; HIRQ/CMOK publiés au fil de l'eau ;
- secteur : **190 909** cycles (horloge CD, 150 secteurs/s à double vitesse) ;
- seek : modèle matériel Sega (plafond 500 ms) par défaut, horloge Saturnus en
  compatibilité de relecture ;
- tampon 200 blocs, filtres/partitions chaînés, DAE/ADPCM non modélisés.

### DMA

- coût par unité = somme des accès source et destination
  (`dma_access_cost`) ; priorités, vol de cycle et burst du DMAC SH-2 non
  modélisés.

## Plan « pareil que le SH-2 », par ordre de valeur

1. **SCU DSP** : l'absence est le trou le plus visible (effets, calculs). Porter
   la table depuis les trois oracles, l'exécuter et comparer `MCIPD`/`MD` sur
   une scène qui l'utilise.
2. **68000 son** : extraire la table de cycles par opcode du cœur Mega Drive et
   la comparer à Ymir/Yabause ; le budget global est déjà aligné, pas le détail.
3. **VDP1** : durée par commande (16 cycles/fetch + pixels) au lieu de la
   constante 16 250, validée sur la liste de commandes du rejeu.
4. **SCSP** : DSP interne (effets) et vérification des slots/timers
   échantillon par échantillon.
5. **SMPC** : automate complet (STAT, RESET, horloges) et service par défaut
   une fois mesuré.
6. **DMA/DMAC** : priorités et vol de cycle.

Chaque étape suit la règle générale : un ancien patch (constante 16 250,
seuil SF, cadence CD) peut n'être qu'un bidouillage partiel du même problème ;
il est réexaminé avec les trois oracles avant d'être conservé ou remplacé.

## Règle générale

**Un patch ancien est possiblement faux.** Patcher un problème de fidélité réel
implique qu'un ancien patch n'était peut-être qu'un bidouillage partiel du même
problème, ou un effet de bord : avant de le conserver, de l'empiler ou de le
généraliser, le réexaminer avec les oracles et vérifier qu'il reproduit encore
ses mesures. Les marqueurs de rejeu sont la preuve, pas la mémoire du patch.
