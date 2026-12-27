# PC Engine — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [pcengine.fr.md](pcengine.fr.md), par lecture
du code, des manuels Hudson (HuC6280, HuC6270, HuC6260, PSG) et de pcetech. Les corrections sont dans m0boy et
épinglées par `tests/test_pce_hw.c`, écrit d'après ces références et vu en échec avant (contrôle par contrôle).
Les numéros sont ceux de la section 0 de l'audit.

Films : le film Bonk 3 (PCEHawk, 68 420 trames, rejoué par le pont deepeel) donne la même suite de WRAM, trame
par trame, et la même VRAM aux trames témoins avant et après. Aucun autre film PC Engine n'était rejouable
(Shinobi ne l'est par aucun émulateur actuel) : le profil TurboNyma n'est pas vérifié après le changement du
compteur raster. `test_pce_e2e.py`, `test_pce_port.py`, `test_pce_vdc` et les tests PC Engine de deepeel passent.

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | ADC décimal sans ajustement du chiffre haut | confirmé | corrigé (interpréteur et `pce_gen.h`) |
| 2 | RCR | en partie : `$40` ne déclenchait jamais et les petites valeurs déclenchaient dans le blanking ; le « décalage d'une ligne » des autres valeurs est réfuté (compteur à 64 la ligne précédant l'affichage) | corrigé ; en 263 lignes la 263e n'est toujours pas comptée |
| 3 | Timer | période `load+2` et acquittement par lecture de `$1402` confirmés ; « `$1402` relu complémenté » réfuté (les bits relus sont ceux écrits), il manquait seulement les bits hauts du tampon | corrigé ; le profil de film PCEHawk garde `load+2` |
| 4 | TSB : Z sur `M \| A` | réfuté : pcetech donne « Z si le résultat est nul » pour TSB et TRB, contrairement au 65C02 ; c'est TRB (`M & A`) qui s'en écarterait, le manuel ne tranche pas | non changé, à mesurer |
| 5 | Première ligne à `BYR+1` | confirmé (intention du code, manuel : `BYR+1` pour une écriture en cours d'affichage) | corrigé ; `test_pce_vdc` encodait le décalage |
| 6 | Lectures VCE | confirmé | corrigé |
| 7 | Fréquence du bruit PSG | confirmé (manuel PSG §2.3.3) | corrigé ; NF = 0, non documenté, pris pour un demi-pas (non vérifié) |
| 8 | R6 écrit canal actif | confirmé | corrigé |
| 9 | `JMP (abs)` à cheval sur une page | confirmé | interpréteur corrigé ; **l'émetteur `recompiler/src/system/pce/emitter.cpp` replie encore la page** (à corriger par l'agent recompilateurs) |
| 10 | HuCard 384 Kio, mappers SF2 et Populous | confirmé | 384 Kio corrigé dans `huc6280_map` (le recompilateur est à vérifier sur ce découpage) ; SF2 et Populous à faire |
| 11 | Instantanés | confirmé pour `pce_host --explore` (le processeur rattrapait tout l'écart après un retour en arrière) ; `fl_no` du pont non revérifié | hôte corrigé |
| 12 | `huc_isa.c` : TAM/TMA | confirmé | corrigé, test dans `test_dpisa` |
| 13 | Mode T : +2 cycles au lieu de +3 | confirmé par le manuel | non changé : faible, temporisation |
| 14 | P empilé avec T après SET | non revérifié | non changé (réglage de compatibilité `pce_php_raw`) |
| 15 | Manette | non revérifié | à faire |
| 16 | VDC : DVSSR, LENR, DMA | non revérifié | à faire (temporisation) |

Signalé en passant : `test_pce_psg` (m0boy) échouait avant ces changements (phase de forme d'onde arrondie au
pas près) et échoue encore.
