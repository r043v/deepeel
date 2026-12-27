# Game Boy / Game Boy Color — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [gameboy.fr.md](gameboy.fr.md), par lecture du
code et de Pan Docs ; « connaissances » signale ce qui n'est pas vérifié sur un document. Les corrections sont
épinglées par `m0boy/targets/meta/tests/hw_rules.c` (tests `meta_hardware_rules` et `meta_hardware_rules_rom_ram`, vus en échec avant). Les numéros sont
ceux de la section 10 de l'audit.

Aucun film ni ROM GBC n'était disponible : les écarts de temps ne sont pas corrigés. Le patch deepeel
(`cmake/m0boy-tas-compat.patch`) portait déjà les corrections de la RAM MBC3 et du port série ; elles sont passées
dans le runtime m0boy et le patch a été régénéré (les réglages de films y restent).

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | CGB natif : accès constants sans `VBK`/`SVBK`, `STOP` = NOP | non revérifié ici : recompilateur, confié à un autre agent | à transmettre |
| 2 | MBC3 + RTC : RAM cartouche perdue | confirmé, plus large que dit : avec pile, toute écriture passe par le chemin lent et était jetée | corrigé |
| 3 | HDMA : premier bloc HBlank « perdu » | partiellement faux : le bloc n'est pas perdu, il est retardé à la HBlank suivante (`hdma_len` n'est pas décompté). Pan Docs demande la copie immédiate ; LCD éteint et HALT confirmés par lecture | non changé : temporisation, à valider sur films ; piste : `gbl_evt_invalidate()` à l'armement |
| 4 | Condition Y de la fenêtre, `WX` 0/166, effets en cours de ligne | condition Y confirmée par lecture ; `WX` non revérifié | à faire avec les rendus C, assembleur et shader |
| 5 | IRQ STAT parasites DMG, temps à l'allumage du LCD | absence confirmée par lecture | non changé : temporisation |
| 6 | DMA OAM DMG instantané | choix documenté dans le code ; modèle fin sous `GBL_OAM_DMA_BUS` | non changé |
| 7 | Fronts DIV/TAC, rechargement de TIMA | modèle fin sous `GBL_TIMER_EDGE` seulement, confirmé | non changé : temporisation |
| 8 | APU calculé par trame | confirmé, limite assumée en tête de `gbl_apu.c` | à faire (grand chantier) |
| 9 | Port série : `SB` non décalé, horloge rapide CGB, `SC` bit 1, annulation | confirmé | corrigé |
| 10 | Mappeurs : MBC0+RAM inaccessible, puces dédiées, masque de banques | `$08/$09` et masque confirmés par lecture | `$08/$09` corrigé (cas `meta_hardware_rules_rom_ram`) ; masque 72/80/96 banques non fait (codes d'en-tête que Pan Docs tient pour douteux) ; puces dédiées à faire |
| 11 | MBC1 en natif et en flux | non revérifié : recompilateur pour la partie native | à transmettre |
| 12 | RTC : 60 trames par seconde, temps hors tension | confirmé par lecture | à faire (hôtes) |
| 13 | État après boot CGB | `F=$00` au lieu de `$80` confirmé et corrigé ; `DE`/`HL` : Pan Docs est d'accord avec le code ; mode compatibilité DMG absent | `F` corrigé, mode compatibilité à faire |
| 14 | Tests pixel CGB, `OPRI`, HDMA/GDMA en mode 3 | non revérifié | à faire |
| 15 | Sauvegardes différées, `gbl_hdma_pend` absent des états | non revérifié en détail | à faire |
| 16 | IRQ manette sans filtrage par la sélection `P1` | confirmé | non changé : change les IRQ vues par les films, aucun pour valider |

L'audit note aussi que `test_meta_cgb_e2e.py` et `test_meta_rtc_e2e.py` ne fournissent aucune couverture, donc
n'exécutent que l'interpréteur : non revérifié, à transmettre avec les points 1 et 11.
