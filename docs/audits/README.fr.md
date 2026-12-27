# Audits de fidélité des cœurs, poste par poste

Règle : des audits réguliers sur chaque cœur, tous les résultats conservés ici, puis les corrections faites une à une par un
agent dédié. Un audit n'est pas une preuve : chaque écart est revérifié (code et référence) avant d'être corrigé.

## Déroulement

1. **Audit** (DeepSeek ou agent disponible) : un rapport par cœur, `docs/audits/<console>.fr.md`.
2. **Contre-vérification** des écarts à impact élevé ou moyen : confirmé, réfuté, incertain, avec la preuve.
3. **Correction** par un agent dédié : test écrit d'après la référence, vu en échec, puis la correction ; films et
   empreintes de référence rejoués.
4. Quand un audit finit, le suivant de la file est lancé. Un cœur corrigé repasse en fin de file.

Vérification d'ensemble des audits, des contre-vérifications et des corrections (exactitude, couverture, restes et
protocole) : [META-AUDIT](META-AUDIT.fr.md).

## File

| Ordre | Cœur | Audit | Contre-vérification | Corrections |
|---|---|---|---|---|
| 0 | Saturn | [FIDELITE](../platform/saturn/FIDELITE.fr.md) | [CONFORMITE](../platform/saturn/CONFORMITE.fr.md) ; lots [A](../platform/saturn/CONTRE-FIDELITE-A.fr.md) et [B](../platform/saturn/CONTRE-FIDELITE-B.fr.md) rendus | VDP1, VDP2 faits ; SH-2, SCU, SMPC, CD en cours ; SCSP, 68000, HLE à faire |
| 1 | Mega Drive | [rendu](megadrive.fr.md) | [CONFORMITE](megadrive-conformite.fr.md) | DMA, ports VDP, miroirs RAM, PSG faits ; rendu (shadow, entrelacement), PAL, HV, 6 boutons, mappers à faire |
| 2 | NES | [rendu](nes.fr.md) | [CONFORMITE](nes-conformite.fr.md) | CPU, PPU, APU, manette faits ; DMC, IRQ de trame, mappers, temporisation à faire |
| 3 | SNES | [rendu](snes.fr.md) | [CONFORMITE](snes-conformite.fr.md) | LoROM, DSP-1, `$6000`, WRIO, demi-teinte, SBC, ports SPC, registres DMA, `.srm` (fenêtre PC) faits ; ExHiROM, SA-1, SPC7110, temporisation à faire |
| 4 | Game Boy / GBC | [rendu](gameboy.fr.md) | [CONFORMITE](gameboy-conformite.fr.md) | RAM MBC3, port série, boot CGB, ROM+RAM `$08/$09` faits ; HDMA, fenêtre, temporisation, puces dédiées à faire |
| 5 | PC Engine | [rendu](pcengine.fr.md) | [CONFORMITE](pcengine-conformite.fr.md) | CPU, RCR, BYR, timer, VCE, PSG, 384 Kio faits ; mappers SF2/Populous, VDC DMA, temporisation, manette à faire |
| 6 | Master System, Game Gear, SG-1000, MSX | [rendu](sms-msx.fr.md) | [CONFORMITE](sms-msx-conformite.fr.md) | compteur H, stéréo GG, coïncidences TMS9918 faits ; 224 lignes, PAL, `$3E`, manette 2, clavier MSX à faire |
| 7 | Neo Geo | [rendu](neogeo.fr.md) | [CONFORMITE](neogeo-conformite.fr.md) | miroirs des ports Z80, octets en palette faits ; carte mémoire, protections, services HLE à faire |
| 8 | Neo Geo Pocket | [rendu](ngp.fr.md) | [CONFORMITE](ngp-conformite.fr.md) | HALT, IRQ, timers, micro-DMA, ADC/SBC, MULA, son, palette mono, police, flash faits ; cycles, V-INT/fenêtre, géométrie flash, RTC à faire |
| 9 | WonderSwan | [rendu](wonderswan.fr.md) | [CONFORMITE](wonderswan-conformite.fr.md) | priorité et rebouclage des sprites, banque RAM au reset, pont de fourches, colonnes des films faits ; cycles, bus ouvert, EEPROM/RTC, son à faire |
| 10 | Vectrex, Cortex-M0+, DOS | [Vectrex](vectrex.fr.md), [Cortex-M0+](m0plus.fr.md), [DOS](dos.fr.md) | à faire | — |

GBA et GP32 sont confiées à un autre agent.
