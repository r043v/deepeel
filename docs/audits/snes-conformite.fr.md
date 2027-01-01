# Super Nintendo — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [snes.fr.md](snes.fr.md), par lecture du code et
des notes matérielles (Fullsnes) ; « connaissances » signale ce qui n'est pas vérifié sur un document. Les corrections
sont épinglées par des cas de `m0boy/tests/test_snes_runtime.c` vus en échec avant. Les numéros sont ceux de la
section 10 de l'audit.

Non vérifié sur films ni sur ROM réelle : aucune cartouche concernée (LoROM de plus de 2 Mio, DSP-1) n'a été rejouée.
Les réglages du profil snes9x (films) sont conservés là où ils diffèrent (SRAM LoROM en `$6000`, demi-teinte sur le
fond). Passent après correction : `snes_runtime_bus_interrupt`, `snes_vulkan` (64 trames identiques au logiciel),
`snes_native_end_to_end`, `snes_recompilation_total`, `snes_port_end_to_end`.

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | LoROM : banques `$40-$7D`/`$C0-$FF` repliées sur les 2 premiers Mio | confirmé. Une précision de l'audit est fausse : sous 2 Mio ces banques répètent la ROM, elles ne sont pas en bus ouvert (connaissances) | corrigé (runtime) ; l'émetteur ne compile toujours pas ces banques en LoROM : à transmettre |
| 2 | Pas de sauvegarde `.srm` sur disque ; SRAM 64/128 Kio absentes | confirmé | fenêtre PC : `.srm` faite (`--save`, cas de `test_pc_target.py`) ; restent BW-RAM SA-1, RAM GSU, harnais, player, et les tailles 64/128 Kio (format d'état) |
| 3 | DSP-1 : DR/SR décodés par parité d'octet, fenêtre HiROM incomplète | confirmé. Faux dans l'audit : « octet bas/haut selon A0 » — la lecture de SR rend l'octet haut du registre, DR enchaîne les deux octets à la même adresse | corrigé (`$00-$1F` en HiROM ; LoROM avec RAM : `$20-$3F`, 1er janvier 2027) ; les banques HiROM `$20-$2F` des cartes DSP-1B restent en SRAM : les DSP-1 SHVC-1K1B y mirroitent la leur et l'en-tête ne distingue pas les deux cartes (il faudrait une base de cartes). LoROM 2 Mio (`$60-$6F`, prototypes selon Fullsnes) non émulé |
| 4 | ExHiROM : banques `$80-$BF` dans la mauvaise moitié | confirmé | à faire : la même ligne dans `snes.c`, `snes_cpu.c` et `emitter.cpp` doit changer ensemble, sinon le natif diverge ; à transmettre |
| 5 | WRIO pas à `$FF` au reset | confirmé | corrigé |
| 6 | Luminosité N/15 au lieu de (N+1)/16 | incertain : Fullsnes donne (N+1)/16, plusieurs émulateurs de référence N/15 (connaissances) ; aucune mesure | non changé |
| 7 | Demi-teinte refusée sur le fond en couleur fixe | confirmé (Fullsnes, `$2131`) | corrigé (rendu et shader), comportement snes9x gardé sous son profil |
| 8 | SRAM LoROM fantôme et ROM lue en `$6000-$7FFF` | confirmé | corrigé ; cartes S-DD1 et profil snes9x gardent la SRAM |
| 9 | SA-1 : timers H/V et IRQ timer | confirmé par lecture (`snes_sa1.c`) | à faire |
| 10 | SuperFX : VCR, `$F0-$F1`, miroir `$3300`, latch R0-R15 | incertain : VCR=4 et l'absence de miroir `$3300` sont aussi le choix d'émulateurs de référence ; `$F0-$F1` probable ; latch non tranché (connaissances) | non changé |
| 11 | SPC700 : écritures `$F4-$F7` absentes de l'ARAM | confirmé (harnais m0boy seulement) | corrigé ; deepeel fixe l'option lui-même |
| 12 | Auto-joypad publié dès le début du VBlank | confirmé par lecture | non changé : temporisation, à valider sur films |
| 13 | Sortie 256, une trame en entrelacé, 224 lignes, rendu à la ligne | limites documentées | non changé |
| 14 | DMA : source MMIO non filtrée, alignement, HDMA réactivé | filtre confirmé (Fullsnes), reste non revérifié | filtre corrigé ; temporisation non changée |
| 15 | SPC7110 : banque `$50`, statut `$480C` | non revérifié en détail | à faire |
| 16 | SBC décimal 8 bits sans V | confirmé | corrigé (interpréteur et macros natives) |
| 17 | Reset incomplet des registres PPU/DMA | DMA confirmé (Fullsnes : `$43xx` à `$FF`) ; les registres PPU y sont marqués « ? », rien à imposer | DMA corrigé |

Restent aussi les écarts faibles de l'audit (18 à 30), non revérifiés.
