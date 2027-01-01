# Neo Geo Pocket — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [ngp.fr.md](ngp.fr.md), par lecture du code et
des documents (manuel TLCS-900/H, fiche TMP95C061, `ngpcspec`, `ngpcsound`) ; « connaissances » signale ce qui n'est
pas vérifié sur un document. Les corrections sont épinglées par `m0boy/targets/ngp/tests/ngp_fidelity_test.c`
(`ngp_fidelity_test`) et `tests/test_ngp.c`, vus en échec avant. Les numéros sont ceux de la section 12 de l'audit.

Non vérifié sur films ni sur ROM réelle. Les corrections des timers, de HALT, de `EI 1` et du micro-DMA changent la
temporisation vue par les programmes : les empreintes d'exécutions NGP antérieures ne sont plus comparables.
Passent après correction : `ngp_fidelity_test`, `ngp_end_to_end`, `ngp_port_end_to_end`, `ngp_vulkan` (200 trames
identiques au logiciel ; l'ancien shader y échoue dès la première).

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | `HALT` jamais réveillé | confirmé | corrigé |
| 2 | Son constant sur toute la trame | confirmé | corrigé : échantillonnage pendant l'avance de la puce |
| 3 | PSG mixé en mono | confirmé | corrigé |
| 4 | `.ngpflash` jamais rechargé | confirmé (le chargement d'un bloc hors image n'était pas borné non plus) | corrigé, borné |
| 5 | `SYSFONTSET` | confirmé : un mot par pixel, écriture jusqu'à `$CFFF` | corrigé : 256 tuiles indexées par code (les codes absents de la police sont vides) |
| 6 | Mode mono : demi-palette P.C×8 | **audit faux** : il jugeait le rendu logiciel conforme ; `pal_hi` vaut `$2000`, le logiciel ignorait donc P.C comme le shader | corrigés tous deux ; déduit des 16 entrées par plan de la palette, non mesuré |
| 7 | Timers deux fois trop lents | confirmé (`ngpcsound` : T1 = 48 kHz = 128 horloges CPU) | corrigé |
| 8 | Micro-DMA : `DMAC=0`, canaux impairs de `LDC`, fin de transfert en niveau 7 forcé | confirmé | corrigés (fin de transfert par `INTETC01/23`) |
| 8 bis | Transferts instantanés et sans regard sur le masque | confirmé par la fiche | masque corrigé (requête retenue sous le masque 7, servie quand il baisse) ; durée comptée le 1er janvier 2027 (8 états, 12 pour 4 octets, plus la pénalité des accès 8 bits à la cartouche ou impairs), reportée sur le tick suivant (`ngp_fidelity_test`) |
| 9 | `ADC`/`SBC` à la borne de retenue | confirmé, et le code traduit avait le même défaut | corrigés (interpréteur et émetteur) |
| 10 | `$87E0` réinitialise la console ; verrou `$87F0` absent | incertain : la référence citée (MAME) n'est pas parmi les documents ; `ngpcspec` dit le mode verrouillé sans donner la clé | non changé |
| 11 | Flash (géométrie, identifiants, puce 2, ET binaire) | confirmé | corrigés : blocs 64 Kio et 32+8+8+16 au sommet, `VECT_FLASHERS` par numéro de bloc, déverrouillage de la puce 2, programmation qui ne fait qu'effacer des bits ; identifiants (`0x90`) et effacement de puce ajoutés le 1er janvier 2027 (`ngp_fidelity_test`) ; protection absente, aucun document local n'en décrit la séquence ; géométrie reprise de l'audit (devwiki, MAME), non mesurée |
| 12 | V-INT indépendant de la fenêtre | confirmé (`ngpcspec` : V-INT après la ligne `WBA.V+WSI.V`) | corrigé le 1er janvier 2027 : l'interruption suit le bas de la fenêtre (plafonné à 152), la frontière de trame reste à la ligne 152 (`ngp_fidelity_test`) |
| 12 bis | Ligne 151 non rafraîchie, latch de la fenêtre | incertain (aucun document de première main) | non changé |
| 13 | `PO.H/PO.V` sur les plans de scroll | non retenu : `ngpcspec` ne le dit que pour les sprites ; la source contraire est secondaire | non changé |
| 14 | `EI 1`, `SWI 3-6` | confirmé | corrigés ; `INTNEST` et l'IRQ RTC restent absents |
| 15 | Modes 16 bits/PPG/PWM, `TREG=0` | confirmé (fiche) | corrigés le 1er janvier 2027 (`TREG=0` : 256 comptes ; modes 16 bits, PPG, PWM des deux paires, `ngp_fidelity_test`) ; le niveau des sorties PPG/PWM sur les broches n'est pas modélisé ; les cycles PWM 2^6-1 à 2^8-1 viennent d'une figure non lisible en texte |
| 16 | RTC figée | confirmé | corrigé le 1er janvier 2027 : l'horloge avance d'une seconde par 6 144 000 cycles émulés depuis le 1er janvier 2026 (rejeux identiques) ; l'écriture des registres et l'alarme restent absentes |
| 17-18 | Services du BIOS HLE, manette | non revérifiés | à faire |
| 19 | `MULA` ne décrémente pas XHL et efface N/C | confirmé | corrigé |
| 19 bis | Barème de cycles (états comptés pour des cycles) | confirmé sur les exemples | non changé : temporisation, à valider sur films |
| 19 ter | `DAA`, bits 5/3 de F, `SWI 1` sans SR | non revérifiés | à faire |
| 20 | deepeel : noms des vecteurs série inversés | confirmé | corrigé ; le reste du point 20 non revérifié |

Hors audit (même défaut que sur WonderSwan) : deepeel n'inversait `LE/GT` et `ULE/UGT` que dans un sens, une fourche
sur ces conditions ne prenait donc pas toujours l'autre issue. Corrigé (`tests/test_ngp.c`).
