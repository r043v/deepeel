# NES — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [nes.fr.md](nes.fr.md), par lecture du
code et des pages du wiki NESdev ; les corrections sont épinglées par un test vu en échec avant (71 contrôles).
Les numéros sont ceux de la section 7 de l'audit.

Non vérifié sur films : aucune ROM NES accompagnée d'un film n'était disponible. Les corrections changent ce que
le programme lit (`$2002` bit 5, `$2007` palette, `$4016`, `$4015` pendant le rendu son, opcodes non officiels) ;
aucune ne change la cadence des lignes, du NMI ou du DMA. Les 13 tests NES de deepeel et les tests NES de m0boy
(`nes_port_end_to_end`, `test_nes_e2e.py`, `nes_vulkan_test`) passent.

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | Priorité des sprites inversée | confirmé (trois rendus) | corrigé |
| 2 | Enveloppes sans redémarrage ni diviseur | confirmé | corrigé |
| 3 | Triangle : compteur linéaire absent, séquence | confirmé (l'amplitude divisée par 2 relevait du mixeur) | corrigé |
| 4 | Bruit : `$400F` écrase la période, +1, mode court, halt | confirmé | corrigé |
| 5 | DMC absent | confirmé | corrigé : canal, `$4010`–`$4013`, lecture mémoire (4 cycles volés), IRQ, `$4015` et niveau de sortie par ligne ; conflits de lecture des manettes non faits (test `nes_fidelity`) |
| 6 | Sauvegarde batterie absente | confirmé par lecture | à faire dans l'hôte commun (ce n'est pas un écart du cœur) |
| 7 | PAL absent | confirmé | à faire (grand chantier) |
| 8 | `$2007` palette renvoie le tampon | confirmé | corrigé (gris compris) |
| 9 | Débordement de sprites | confirmé | corrigé, à la granularité de la ligne |
| 10 | Granularité à la ligne (dots, VBL, courses) | confirmé | non changé : temporisation, à valider sur films |
| 11 | NMI immédiat par `$2000` | confirmé | non changé : temporisation, à valider sur films |
| 12 | Gris et emphasis à l'image | confirmé | à faire (rendus et shader ; la lecture `$2007` en gris est faite) |
| 13 | OAMADDR non remis à 0 | confirmé | remise à 0 corrigée ; départ d'évaluation depuis OAMADDR non fait |
| 14 | DMC DMA, DMA OAM 513/514 | confirmé | DMA DMC servi à la ligne (audit 5) ; alignement 513/514 et conflits non faits |
| 15 | `$4017` et IRQ de trame | confirmé | corrigé : séquenceur de trame cadencé par ligne CPU, `$4017`, drapeau IRQ de trame et `$4015` ; précision à la ligne, pas au cycle (test `nes_fidelity`) |
| 16 | Opcodes non officiels | confirmé | corrigés dans l'interpréteur ; les instables n'ont que longueur et cycles |
| 17 | Délai d'IRQ après CLI/PLP | confirmé | non changé (temporisation) |
| 18 | BRK empile PC+1 | confirmé | corrigé |
| 19 | Reset logiciel efface A/X/Y | confirmé, effet pratique nul : `nes6502_reset` ne sert qu'à l'allumage | non changé |
| 20 | Mixeur linéaire écrêté, APU non cadencé sur le CPU | confirmé | corrigé : mixeur, et compteurs de longueur cadencés sur le temps CPU, avec ou sans rendu du son ; enveloppes et balayages restent avancés au rendu |
| 21 | Miroir piloté par le mapper absent | confirmé | corrigé : m0boy le faisait déjà ; le pont deepeel applique MMC1, MMC3 `$A000` et AxROM (MMC5 `$5105` : les quatre dispositions à deux pages ; 4 écrans non faits) |
| 22 | IRQ MMC3 | confirmé dans le pont : compteur évalué au retour de trame, jamais rechargé à 0, indépendant du rendu (m0boy correct) | corrigé dans le pont : un pas par ligne rendue, pré-rendu compris ; filtre A12 réel et révisions non faits (test `nes_mmc3`) |
| 23 | MMC5 limité au PRG/CHR de base | confirmé | partiel : IRQ de ligne `$5203`/`$5204` (à la ligne près), multiplieur `$5205`/`$5206` et `$5105` sur les deux pages de la console dans le pont (`nes`) ; restent ExRAM, mode remplissage, split, PRG-RAM `$5113`, CHR 8×16 et son |
| 24 | MMC1 incomplet | confirmé | miroir corrigé (pont) ; écritures consécutives (l'interpréteur n'émet pas la double écriture des RMW), PRG-RAM et SUROM non faits |
| 25 | Conflits de bus | non revérifié en détail | non changé : dépend de la carte (sous-type NES 2.0), les jeux écrivent des valeurs égales à la ROM |
| 26, 27, 32 | Générateur : trainer, écritures indexées de banque, PRG-RAM | confirmés : trainer non sauté ; UxROM sans sortie de région sur écriture indexée, `(zp),Y` sans contrôle de banque ; PRG-RAM sans pile retirée sur PC | corrigés (PRG-RAM : toujours absente sur META et Pokitto) |
| 28, 29 | Mode recompilé rapide | limite documentée du mode | non changé |
| 30 | `$4016` sans les bits hauts `$40` | confirmé | corrigé |
| 31 | UxROM 32 Kio et tailles non puissance de 2 | confirmé (`banked` faux à 32 Kio, masque `banks-1` faux à 48 Kio) | corrigé : runtime, code recompilé (profil compris) et pont deepeel ; numéro de banque replié sur les banques présentes. Tests `nes_fidelity`, `nes_end_to_end`, `test_nes` |
| 33 | `--no-render` fige `v` | confirmé | corrigé |
| 34 | `src/cpu/m6502` : Z pour `$80`, branche non prise, B sur NMI/IRQ | confirmé | corrigé, avec en plus BRK compté 14 cycles au lieu de 7 (non signalé par l'audit) |

Le registre `src/profiles/nes.c` décrivait à l'envers les bits de `$4015` et `$4017` (confirmé, corrigé).
